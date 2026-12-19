//gx webgpu backend vs the sw golden model (NGC_GX_WEBGPU builds w/ an adapter , skipped otherwise) :
//  probes : raster.wgsl's coverage + attributes (z , colors , texcoords) of single pixels against setup/'s
//    gx_px_* on random triangles (sizes from slivers to the guard band , perspective w , projective q , tiny q) and on
//    random records (planes of any width , a setup never makes most of them : every branch of the 64 bit math)
//  efb : random flat/gouraud/perspective triangles through both backends (tev : 1 stage passing color 0 ,
//    alpha test always or a random greater) w/ random efb formats , z modes , early z , field masks , update masks ,
//    scissor + offset , then the whole efb (color + z) , the bounding box and peeks must match , pokes must land the same
//  fail : an uncaptured webgpu error sets gx_be_failed
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/setup/setup.h"
#include "platform/plat.h"
#ifdef NGC_GX_WEBGPU
#include "gc/gx/webgpu/wg.h"
#endif

#ifdef NGC_GX_WEBGPU
static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

static u32 rs;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}
static f64 frnd(f64 lo, f64 hi)
{
	return lo + (hi - lo) * (f64)(rnd() & 0xFFFFFF) / 16777216.0;
}

static gx_snap S;
static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq++;
}

//a random triangle , kind 0 small , 1 medium , 2 guard band sized , 3 sliver
static void rtri(gx_tri* t, u32 kind, bool persp, u32 ntex)
{
	f64 cx = frnd(300, 1000), cy = frnd(300, 900), r = kind == 0 ? 3 : kind == 1 ? 80
	                                                                             : 900;
	f64 w0 = frnd(0.05, 50);
	for (u32 k = 0; k < 3; k++)
	{
		gx_svtx* v = &t->v[k];
		memset(v, 0, sizeof(*v));
		f64 x = cx + frnd(-r, r), y = cy + frnd(-r, r);
		if (kind == 3 && k == 2)
		{
			x = t->v[0].x / 12.0 + frnd(-0.3, 0.3) + (t->v[1].x - t->v[0].x) / 12.0 * 0.5;
			y = t->v[0].y / 12.0 + (t->v[1].y - t->v[0].y) / 12.0 * 0.5;
		}
		x = x < 0 ? 0 : x > 1365 ? 1365
		                         : x;
		y = y < 0 ? 0 : y > 1365 ? 1365
		                         : y;
		v->x = (s32)(x * 12);
		v->y = (s32)(y * 12);
		v->z = (f32)frnd(-1000, 16777216 + 1000);
		v->w = persp ? (f32)(w0 * frnd(0.2, 5)) : 1.0f;
		for (u32 c = 0; c < 2; c++)
			for (u32 j = 0; j < 4; j++)
				v->clr[c][j] = (rnd() & 3) ? (f32)(rnd() & 255) : (f32)frnd(0, 255);
		for (u32 i = 0; i < ntex; i++)
		{
			u32 m = rnd() % 4;
			v->tex[i][0] = (f32)(m == 0 ? frnd(-4, 4) : m == 1 ? frnd(-1000, 1000)
			                                                   : (f64)(s32)(rnd() % 64) / 8);
			v->tex[i][1] = (f32)frnd(-2, 2);
			u32 mq = rnd() % 4;
			v->tex[i][2] = mq < 2 ? 1.0f : (f32)(mq == 2 ? frnd(-0.5, 3) : frnd(-2e-3, 2e-3));
		}
	}
	t->flags = 0;
}

//a random s64 of a random width
static void rpl(u32 o[2])
{
	s64 v = (s64)((u64)rnd() << 32 | rnd()) >> (rnd() & 63);
	o[0] = (u32)v;
	o[1] = (u32)((u64)v >> 32);
}

//a random record , bbox and edges small enough to be covered at times
static void rprim(gx_prim* p)
{
	memset(p, 0, sizeof(*p));
	p->x0 = (s32)(rnd() % GX_EFB_W);
	p->y0 = (s32)(rnd() % GX_EFB_H);
	p->x1 = p->x0 + (s32)(rnd() % 64);
	p->y1 = p->y0 + (s32)(rnd() % 64);
	for (u32 k = 0; k < 3; k++)
	{
		p->e[k] = (s32)(rnd() % 0x4000) - 0x1000;
		p->dx[k] = (s32)(rnd() % 0x400) - 0x200;
		p->dy[k] = (s32)(rnd() % 0x400) - 0x200;
	}
	p->bias = rnd() & 7;
	p->flags = (rnd() % 9) | (rnd() % 3) << GX_PF_NCOL_SH | (rnd() & rnd() & rnd() & 0xFF) << 8 | (rnd() & rnd() & 0xFF) << 16;
	p->tk[0] = rnd();
	p->tk[1] = rnd();
	for (u32 i = 0; i < 25; i++)
	{
		gx_pl* l = i ? &p->t[(i - 1) / 3][(i - 1) % 3] : &p->z;
		bool flat = rnd() % 4 == 0;//k alone , 0 at times
		rpl(l->k);
		if (flat && (rnd() & 1))
			l->k[0] = l->k[1] = 0;
		if (!flat)
		{
			rpl(l->sx);
			rpl(l->sy);
		}
	}
	for (u32 i = 0; i < 8; i++)
	{
		gx_plc* l = &p->c[i >> 2][i & 3];
		l->k = (s32)rnd() >> (rnd() & 31);
		l->sx = (s32)rnd() >> (rnd() & 31);
		l->sy = (s32)rnd() >> (rnd() & 31);
	}
}

static void t_probe(bool rec)
{
	const u32 NP = 2048, NPR = 8192;
	gx_prim* pr = (gx_prim*)malloc(NP * sizeof(gx_prim));
	u32* pb = (u32*)malloc(NPR * 8);
	u32* out = (u32*)malloc(NPR * 128);
	memset(&S, 0, sizeof(S));
	gx_rs r;
	bp(BP_SCISSOR_TL, 0);
	bp(BP_SCISSOR_BR, 2047 | 2047 << 12);
	bp(BP_SCISSOR_OFS, 171 | 171 << 10);
	u32 n = 0, bad = 0;
	for (; rec && n < NP; n++)
		rprim(&pr[n]);
	for (u32 i = 0; n < NP && i < NP * 4; i++)
	{
		u32 ntex = rnd() % 9;
		bp(BP_GENMODE, ntex | (rnd() % 3) << 4);
		for (u32 k = 0; k < 16; k++)
			bp(BP_TC_SCALE + k, (rnd() & 1) ? rnd() & 0xFFFF : rnd() & 1023);
		gx_rs_setup(&r, &S);
		gx_tri t;
		rtri(&t, rnd() % 4, (rnd() & 3) != 0, ntex);
		if (gx_prim_setup(&r, &t, &pr[n]))
			n++;
	}
	for (u32 i = 0; i < NPR; i++)
	{
		u32 k = rnd() % n;
		const gx_prim* p = &pr[k];
		s32 x = p->x0 - 1 + (s32)(rnd() % (u32)(p->x1 - p->x0 + 3));
		s32 y = p->y0 - 1 + (s32)(rnd() % (u32)(p->y1 - p->y0 + 3));
		pb[i * 2] = k;
		pb[i * 2 + 1] = ((u32)x & 0xFFFF) | (u32)y << 16;
	}
	wg_write(WG_B_PRIM, 0, pr, n * (u32)sizeof(gx_prim));
	wg_write(WG_B_TILE, WG_TL_IDX * 4, pb, NPR * 8);
	WGPUComputePipeline pp = wg_pipeline("rs_probe");
	CHECK(pp != 0);
	if (pp)
	{
		wg_run(pp, &NPR, 1, NPR / 64, 1, 1);
		wg_read(WG_B_OUT, 0, out, NPR * 128);
		for (u32 i = 0; i < NPR; i++)
		{
			const gx_prim* p = &pr[pb[i * 2]];
			s32 x = (s32)(s16)(pb[i * 2 + 1] & 0xFFFF), y = (s32)pb[i * 2 + 1] >> 16;
			s32 e[3];
			gx_px_edges(p, x, y, e);
			const u32* o = out + i * 32;
			u32 want[26];
			memset(want, 0, sizeof(want));
			want[0] = gx_px_in(p, e);
			want[1] = gx_px_z(p, x, y);
			u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
			for (u32 c = 0; c < ncol; c++)
				for (u32 j = 0; j < 4; j++)
					want[2 + c * 4 + j] = (u32)gx_px_color(p, c, j, x, y);
			for (u32 t = 0; t < ntex; t++)
				gx_px_tc(p, t, x, y, (s32*)&want[10 + t * 2]);
			if (memcmp(o, want, sizeof(want)) != 0)
			{
				if (bad++ < 5)
					for (u32 j = 0; j < 26; j++)
						if (o[j] != want[j])
							printf("FAIL rs_probe %u (prim %u , %d,%d) word %u : gpu 0x%08X sw 0x%08X\n", i, pb[i * 2], x, y, j, o[j], want[j]);
			}
		}
	}
	CHECK_EQ(bad, 0);
	free(pr);
	free(pb);
	free(out);
}

static u32* wfb;

static bool efb_same(const char* what)
{
	wg_fb_copy(wfb);
	for (u32 i = 0; i < WG_FB_WORDS; i++)
		if (wfb[i] != sw_efb[i])
		{
			u32 p = i % (GX_EFB_W * GX_EFB_H);
			printf("FAIL gx_webgpu efb %s : %s %u,%d sw 0x%06X webgpu 0x%06X\n", what, i >= GX_EFB_W * GX_EFB_H ? "z" : "color",
			       p % GX_EFB_W, p / GX_EFB_W, sw_efb[i], wfb[i]);
			fails++;
			return false;
		}
	return true;
}

static void t_efb()
{
	wfb = (u32*)malloc(WG_FB_BYTES);
	memset(&S, 0, sizeof(S));
	memset(sw_efb, 0, SW_EFB_PIX * 8);
	gx_be_webgpu.reset();
	sw_shade_hook = 0;
	//tev : 1 stage , color = ras color 0 , alpha = ras alpha , alpha test always
	bp(BP_TEV_ORDER, 0);
	bp(BP_TEV_COLOR, 10 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19);
	bp(BP_TEV_ALPHA, 5 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19);
	bp(BP_TEV_KSEL + 0, 0 | 1 << 2);
	bp(BP_TEV_KSEL + 1, 2 | 3 << 2);
	bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
	for (u32 round = 0; round < 24; round++)
	{
		bp(BP_GENMODE, 1 << 4);
		bp(BP_PE_CTRL, (rnd() % 3) | (rnd() & 1) << 6);
		bp(BP_ZMODE, (rnd() & 3 ? 1 : 0) | (rnd() % 8) << 1 | (rnd() & 1) << 4);
		bp(BP_BLEND, (rnd() & 3 ? 8 : 0) | (rnd() & 1) << 4);
		bp(BP_FIELD_MASK, rnd() & 3 ? 3 : rnd() % 3);
		bp(BP_ALPHA_TEST, rnd() & 1 ? 7 << 16 | 7 << 19 : (rnd() & 255) | 4 << 16 | 7 << 19);
		if (rnd() & 1)
			for (u32 k = 0; k < 2; k++)
			{
				u32 lo = rnd() & 1 ? 0x3FF : rnd() % 1024, hi = rnd() & 1 ? 0 : rnd() % 1024;
				gx_be_sw.bbox_set(k, lo, hi);
				gx_be_webgpu.bbox_set(k, lo, hi);
			}
		u32 ox = 171 - (rnd() % 3) * 20, oy = 171 - (rnd() % 3) * 20;
		bp(BP_SCISSOR_OFS, ox | oy << 10);
		u32 x0 = 342 + rnd() % 100, y0 = 342 + rnd() % 100;
		bp(BP_SCISSOR_TL, y0 | x0 << 12);
		bp(BP_SCISSOR_BR, (y0 + 200 + rnd() % 400) | (x0 + 200 + rnd() % 600) << 12);
		gx_tri t[64];
		u32 n = 1 + rnd() % 64;
		bool persp = (rnd() & 1) != 0;
		for (u32 i = 0; i < n; i++)
			rtri(&t[i], rnd() % 8 == 0 ? 2 : rnd() % 2, persp, 0);
		gx_be_sw.draw(&S, t, n);
		gx_be_webgpu.draw(&S, t, n);
		if (!efb_same("draw"))
			break;
		u16 bs[4], bw[4];
		gx_be_sw.bbox_get(bs);
		gx_be_webgpu.bbox_get(bw);
		for (u32 k = 0; k < 4; k++)
			CHECK_EQ(bw[k], bs[k]);
	}
	//peek / poke
	for (u32 i = 0; i < 64; i++)
	{
		u32 x = rnd() % GX_EFB_W, y = rnd() % GX_EFB_H;
		bool z = (rnd() & 1) != 0;
		if (i & 1)
		{
			u32 v = rnd();
			gx_be_sw.poke(x, y, z, v);
			gx_be_webgpu.poke(x, y, z, v);
		}
		CHECK_EQ(gx_be_webgpu.peek(x, y, z), gx_be_sw.peek(x, y, z));
	}
	efb_same("poke");
	free(wfb);
}

//an uncaptured webgpu error sets the sticky gx_be_failed (the run exits w/ 3)
static void t_fail()
{
	CHECK(!gx_be_failed);
	u32 w = 0;
	wg_write(WG_B_PRM, WG_PRM_WORDS * 4, &w, 4);
	wg_wait_idle();
	CHECK(gx_be_failed);
	gx_be_failed = false;
}

static int gx_wg_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_webgpu : sw backend not active , skipped\n");
		return 0;
	}
	u64 t0 = plat_time_us();
	if (!gx_be_webgpu.init())
	{
		gx_be_webgpu.term();
		if (!wg_no_adapter)
		{
			printf("gx_webgpu : webgpu init failed\n");
			return 1;
		}
		printf("gx_webgpu : no adapter , skipped\n");
		return 0;
	}
	u64 t1 = plat_time_us();
	rs = 0x12345678;
	t_probe(false);
	t_probe(true);
	u64 t2 = plat_time_us();
	t_efb();
	t_fail();
	printf("gx_webgpu : init %u ms , probes %u ms , efb %u ms\n", (u32)((t1 - t0) / 1000), (u32)((t2 - t1) / 1000),
	       (u32)((plat_time_us() - t2) / 1000));
	gx_be_webgpu.term();
	gc_reset(0x80003100);
	return fails;
}
#else
static int gx_wg_tests()
{
	printf("gx_webgpu : not built (NGC_GX_WEBGPU=OFF) , skipped\n");
	return 0;
}
#endif
UNIT_TEST(gx_webgpu, gx_wg_tests);
