//gx webgpu raster + pe module vs the sw golden model (NGC_GX_WEBGPU builds w/ an adapter , skipped otherwise) :
//  fog : pe.wgsl's 2^-x table against setup/'s , its fog factor (entry pe_fog_probe) against setup/'s
//    gx_fog_factor , random fog states (every type , ortho/perspective , range adjust , a/b/c from the useful
//    ranges , c matched to a , fully random) , random x/z incl. the perspective denominator's zero crossing
//  efb : random triangles through both backends w/ random pe state : blend factors , subtract (no effect) , logic ops ,
//    dst alpha , dither , fog , efb formats , z modes , early z , field masks , update masks , scissor +
//    offset (tev : 1 stage passing color 0 + its alpha , alpha test always) , the whole efb must match
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/setup/setup.h"
#include "gc/gx/setup/fog.h"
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

//random fog regs , type t (0-7) : a , c from the useful ranges , c matched to a (the ramp lands in z's range
//for any exponent , saturation included) , or fully random
static void rfog(u32 t)
{
	bool ortho = (rnd() & 3) == 0;
	u32 bsh = rnd() % 8 ? rnd() % 24 : rnd() & 31;
	u32 bmag = rnd() % 4 ? (rnd() & 0xFFFFFF) >> (rnd() % 24) : rnd() & 0xFFFFFF;
	s32 ae, ce;
	switch (rnd() % 4)
	{
	case 0:
	case 1:
		ae = ortho ? 127 + (s32)(rnd() % 20) - 10 : 100 + (s32)(rnd() % 50);
		ce = 105 + (s32)(rnd() % 30);
		break;
	case 2:
		ae = (s32)(rnd() % 256);
		ce = ae + (ortho ? 0 : 24 - (s32)(bmag ? 32 - __builtin_clz(bmag) : 0)) + (s32)(rnd() % 7) - 3;
		break;
	default:
		ae = (s32)(rnd() & 255);
		ce = (s32)(rnd() & 255);
		break;
	}
	ae = ae < 0 ? 0 : ae > 255 ? 255
	                           : ae;
	ce = ce < 1 ? 1 : ce > 255 ? 255
	                           : ce;
	if (rnd() % 16 == 0)
		ae = 0;
	bp(BP_FOG0, (rnd() & 0x7FF) | (u32)ae << 11 | (u32)(rnd() % 4 == 0) << 19);
	bp(BP_FOG0 + 1, bmag);
	bp(BP_FOG0 + 2, bsh);
	bp(BP_FOG0 + 3, (rnd() & 0x7FF) | (u32)ce << 11 | (u32)(rnd() % 3 == 0) << 19 | (ortho ? 1 : 0) << 20 | t << 21);
	bp(BP_FOG_RANGE, (rnd() % 700) | (rnd() & 1) << 10);
	for (u32 i = 0; i < 5; i++)
		bp(BP_FOG_RANGE_K + i, rnd() % 4 ? (rnd() & 0x3FF3FF) + 0x100100 : rnd());
	bp(BP_FOG_COLOR, rnd());
}

static void t_fog()
{
	const u32 NS = 256, NP = 32 * 1024;//3 words a probe in the tile list buffer
	u32* sl = (u32*)calloc(NS * WG_ST_WORDS, 4);
	u32* pb = (u32*)malloc(NP * 12);
	u32* out = (u32*)malloc(NP * 4);
	gx_fog* fg = (gx_fog*)malloc(NS * sizeof(gx_fog));
	s32 ofs[NS];
	memset(&S, 0, sizeof(S));
	for (u32 s = 0; s < NS; s++)
	{
		rfog(s % 8);
		u32* w = sl + s * WG_ST_WORDS;
		memcpy(w + WG_SW_BP, S.bp, sizeof(S.bp));
		wg_pe_state(&S, w + WG_SA_PE);
		ofs[s] = (s32)(rnd() % 400) - 50;
		w[WG_SW_OFSX] = (u32)ofs[s];
		gx_fog_setup(&fg[s], &S);
	}
	for (u32 i = 0; i < NP; i++)
	{
		u32 s = rnd() % NS, z;
		const gx_fog* f = &fg[s];
		switch (rnd() % 4)
		{
		case 0:
			z = rnd() & 0xFFFFFF;
			break;
		case 1:
			//around den = 0
			z = (u32)(((s64)f->b << f->bsh) + (s32)(rnd() % 64) - 32 + ((s32)(rnd() % 3) - 1) * (1 << f->bsh)) & 0xFFFFFF;
			break;
		case 2:
			z = (rnd() & 1) ? 0xFFFFFF : rnd() % 4;
			break;
		default:
			z = 0xFFFFFF - (rnd() & 0xFFFF);
			break;
		}
		pb[i * 3] = s;
		pb[i * 3 + 1] = (u32)((s32)(rnd() % 700) - 30);
		pb[i * 3 + 2] = z;
	}
	gx_be_webgpu.sync();
	wg_write(WG_B_ST, 0, sl, NS * WG_ST_WORDS * 4);
	wg_write(WG_B_TILE, WG_TL_IDX * 4, pb, NP * 12);
	//pe.wgsl's copy of the 2^-x table , 4 a word
	WGPUComputePipeline pt = wg_pipeline("pe_fog_table");
	CHECK(pt != 0);
	if (pt)
	{
		wg_run(pt, 0, 0, 1, 1, 1);
		wg_read(WG_B_OUT, 0, out, sizeof(gx_fog_exp));
		CHECK(memcmp(out, gx_fog_exp, sizeof(gx_fog_exp)) == 0);
	}
	WGPUComputePipeline pp = wg_pipeline("pe_fog_probe");
	CHECK(pp != 0);
	if (pp)
	{
		wg_run(pp, &NP, 1, NP / 64, 1, 1);
		wg_read(WG_B_OUT, 0, out, NP * 4);
		u32 bad = 0, nz = 0;
		for (u32 i = 0; i < NP; i++)
		{
			u32 s = pb[i * 3];
			u32 want = fg[s].type ? gx_fog_factor(&fg[s], (s32)pb[i * 3 + 1], ofs[s], pb[i * 3 + 2]) : out[i];
			nz += want != 0 && want != 256;
			if (out[i] != want && bad++ < 8)
				printf("FAIL pe_fog_probe %u (state %u type %u , x %d z 0x%06X) : gpu %u sw %u\n", i, s, fg[s].type,
				       (s32)pb[i * 3 + 1], pb[i * 3 + 2], out[i], want);
		}
		CHECK_EQ(bad, 0);
		//the states must reach the inside of the ramp , not just 0 / 256
		CHECK(nz > NP / 16);
	}
	free(sl);
	free(pb);
	free(out);
	free(fg);
}

//a random triangle , kind 0 small , 1 medium , 2 guard band sized
static void rtri(gx_tri* t, u32 kind, bool persp, bool flat)
{
	f64 cx = frnd(300, 1000), cy = frnd(300, 900), r = kind == 0 ? 3 : kind == 1 ? 80
	                                                                             : 900;
	f64 w0 = frnd(0.05, 50);
	for (u32 k = 0; k < 3; k++)
	{
		gx_svtx* v = &t->v[k];
		memset(v, 0, sizeof(*v));
		f64 x = cx + frnd(-r, r), y = cy + frnd(-r, r);
		x = x < 0 ? 0 : x > 1365 ? 1365
		                         : x;
		y = y < 0 ? 0 : y > 1365 ? 1365
		                         : y;
		v->x = (s32)(x * 12);
		v->y = (s32)(y * 12);
		v->z = (f32)frnd(-1000, 16777216 + 1000);
		v->w = persp ? (f32)(w0 * frnd(0.2, 5)) : 1.0f;
		for (u32 j = 0; j < 4; j++)
			v->clr[0][j] = flat && k ? t->v[0].clr[0][j] : (rnd() & 3) ? (f32)(rnd() & 255)
			                                                           : (f32)frnd(0, 255);
	}
	t->flags = 0;
}

static u32* wfb;

static bool efb_same(u32 round)
{
	wg_fb_copy(wfb);
	for (u32 i = 0; i < WG_FB_WORDS; i++)
		if (wfb[i] != sw_efb[i])
		{
			u32 p = i % (GX_EFB_W * GX_EFB_H);
			printf("FAIL gx_wgpu_raster efb round %u : %s %u,%d sw 0x%06X webgpu 0x%06X (blend 0x%06X const alpha 0x%06X pe ctrl 0x%06X fog 0x%06X)\n",
			       round, i >= GX_EFB_W * GX_EFB_H ? "z" : "color", p % GX_EFB_W, p / GX_EFB_W, sw_efb[i], wfb[i],
			       S.bp[BP_BLEND], S.bp[BP_CONST_ALPHA], S.bp[BP_PE_CTRL], S.bp[BP_FOG0 + 3]);
			fails++;
			return false;
		}
	return true;
}

static void t_efb()
{
	wfb = (u32*)malloc(WG_FB_BYTES);
	memset(&S, 0, sizeof(S));
	for (u32 i = 0; i < SW_EFB_PIX * 2; i++)
		sw_efb[i] = rnd() & 0xFFFFFF;
	gx_be_webgpu.reset();
	memcpy((void*)wg_fb_get(), sw_efb, WG_FB_BYTES);
	wg_fb_put(0, WG_FB_WORDS);
	sw_shade_hook = 0;
	//tev : 1 stage , color = ras color 0 , alpha = ras alpha , alpha test always
	bp(BP_TEV_ORDER, 0);
	bp(BP_TEV_COLOR, 10 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19);
	bp(BP_TEV_ALPHA, 5 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19);
	bp(BP_TEV_KSEL + 0, 0 | 1 << 2);
	bp(BP_TEV_KSEL + 1, 2 | 3 << 2);
	bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
	bp(BP_GENMODE, 1 << 4);
	for (u32 round = 0; round < 96; round++)
	{
		//a few state changes per batch (state slots , pe_setup per prim state)
		gx_tri t[48];
		u32 nb = 1 + rnd() % 3;
		bp(BP_PE_CTRL, (rnd() % 4) | (rnd() % 8) << 3 | (rnd() & 1) << 6);
		//multisampling (rgb565_z16) : sample patterns in and out of the 1/12 window
		bp(BP_GENMODE, 1 << 4 | (rnd() & 1) << 9);
		for (u32 r = 0; r < 4; r++)
			bp(BP_AA_PATTERN + r, rnd() & 1 ? 0x666666 : rnd() & 3 ? (rnd() & 0xAAAAAA) | 0x111111
			                                                       : rnd() & 0xFFFFFF);
		u32 ox = 171 - (rnd() % 3) * 20, oy = 171 - (rnd() % 3) * 20;
		bp(BP_SCISSOR_OFS, ox | oy << 10);
		u32 x0 = 342 + rnd() % 100, y0 = 342 + rnd() % 100;
		bp(BP_SCISSOR_TL, y0 | x0 << 12);
		bp(BP_SCISSOR_BR, (y0 + 200 + rnd() % 400) | (x0 + 200 + rnd() % 600) << 12);
		for (u32 b = 0; b < nb; b++)
		{
			bp(BP_ZMODE, (rnd() & 3 ? 1 : 0) | (rnd() % 8) << 1 | (rnd() & 1) << 4);
			//blend : enable , logic , dither , color/alpha update , factors , subtract , op
			u32 bm = (rnd() & 7) | (rnd() % 8 ? 8 : 0) | (rnd() % 4 ? 16 : 0) | (rnd() & 0xFFE0);
			bp(BP_BLEND, bm);
			bp(BP_CONST_ALPHA, (rnd() & 0x1FF));
			bp(BP_FIELD_MASK, rnd() & 3 ? 3 : 1 + rnd() % 2);
			if (rnd() % 3 == 0)
				rfog(rnd() % 8);
			else
				bp(BP_FOG0 + 3, 0);
			u32 n = 1 + rnd() % 48;
			bool persp = (rnd() & 1) != 0, flat = (rnd() & 3) == 0;
			for (u32 i = 0; i < n; i++)
				rtri(&t[i], rnd() % 8 == 0 ? 2 : rnd() % 2, persp, flat);
			gx_be_sw.draw(&S, t, n);
			gx_be_webgpu.draw(&S, t, n);
		}
		if (!efb_same(round))
			break;
	}
	free(wfb);
}

static int gx_wgpu_raster_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_wgpu_raster : sw backend not active , skipped\n");
		return 0;
	}
	if (!gx_be_webgpu.init())
	{
		gx_be_webgpu.term();
		if (!wg_no_adapter)
		{
			printf("gx_wgpu_raster : webgpu init failed\n");
			return 1;
		}
		printf("gx_wgpu_raster : no adapter , skipped\n");
		return 0;
	}
	u64 t0 = plat_time_us();
	rs = 0x9E3779B9;
	t_fog();
	u64 t1 = plat_time_us();
	t_efb();
	printf("gx_wgpu_raster : fog %u ms , efb %u ms\n", (u32)((t1 - t0) / 1000), (u32)((plat_time_us() - t1) / 1000));
	CHECK(!gx_be_failed);
	gx_be_webgpu.term();
	gc_reset(0x80003100);
	return fails;
}
#else
static int gx_wgpu_raster_tests()
{
	printf("gx_wgpu_raster : not built (NGC_GX_WEBGPU=OFF) , skipped\n");
	return 0;
}
#endif
UNIT_TEST(gx_wgpu_raster, gx_wgpu_raster_tests);
