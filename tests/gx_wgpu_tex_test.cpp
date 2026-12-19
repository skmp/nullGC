//gx webgpu textures (webgpu/wg_tex.cpp , wgsl/tex.wgsl) vs the sw golden model (tex/) , NGC_GX_WEBGPU builds
//w/ an adapter , skipped otherwise . the gpu side runs tex.wgsl's tex_probe (tex_sample of quads) :
//  decode : every format (ci w/ the 4 palette formats) , random sizes and bytes , each texel nearest ,
//    against tex_decode_rgba
//  sample : random maps (ram and preloaded w/ any preload type , every format , wrap , filter , lod bias/clamp ,
//    edge/diagonal lod , field mode , mips , npot chains) and random quads (minification to magnification ,
//    coordinates far out) against tex_sample
//  cache : stale until BP_TEX_INVAL , efb copy writes drop the overlapping slots that don't fit their cache
//    regions only (the others at the next xfb copy) , tlut loads change ci
//    textures , a full tc compacts w/o losing stale bytes , tmem writes are seen live (a tlut load over a
//    preloaded texture , a preload over a palette) , more live textures than the old 32mb tc , the sw
//    budget drop (stale ram reread at the same miss)
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/mem/gmem.h"
#include "platform/plat.h"
#ifdef NGC_GX_WEBGPU
#include "gc/gx/webgpu/wg.h"
#endif

#ifdef NGC_GX_WEBGPU
static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define TEX 0x00500000
#define TLUT 0x00600000
#define PRE 0x00700000
#define MAXP 8192

static u32 rs;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}

static void fill(u32 pa, u32 n)
{
	for (u32 i = 0; i < n; i += 4)
		g_w32(pa + i, rnd());
}

static gx_snap S;
static tex_ctx* ctx;
static WGPUComputePipeline pp;
static u32* tb;
static u32* ob;

//one quad probe
struct probe
{
	u32 map, mask;
	s32 st[4][2];
};
static probe* pr;
static u32 np;

//state slot 0 <- S (bp + the tex aux words) , both sides see the new state
static void state()
{
	static u32 sl[WG_ST_WORDS];
	S.seq++;
	memset(sl, 0, sizeof(sl));
	wg_tex_state(&S, sl + WG_SA_TEX);
	memcpy(sl + WG_SW_BP, S.bp, sizeof(S.bp));
	wg_write(WG_B_ST, 0, sl, sizeof(sl));
	tex_setup(ctx, &S);
}

//both sides' bp ops
static void op(u32 reg)
{
	if (reg == BP_PRELOAD)
		tex_preload(&S);
	else if (reg == BP_TLUT_LOAD)
		tex_tlut_load(&S);
	else
		tex_invalidate(&S);
	wg_tex_op(&S, reg);
}

static void tlut(u32 pa, u32 ofs, u32 bytes)
{
	S.bp[BP_TLUT_ADDR] = pa >> 5;
	S.bp[BP_TLUT_LOAD] = ofs | ((bytes + 31) / 32) << 10;
	op(BP_TLUT_LOAD);
}

//map n : regs
static void map(u32 n, u32 m0, u32 m1, u32 fmt, u32 w, u32 h, u32 pa, u32 tl, u32 i1 = 0, u32 i2 = 0)
{
	S.bp[BP_TX(BP_TX_MODE0, n)] = m0;
	S.bp[BP_TX(BP_TX_MODE1, n)] = m1;
	S.bp[BP_TX(BP_TX_IMAGE0, n)] = (w - 1) | (h - 1) << 10 | fmt << 20;
	S.bp[BP_TX(BP_TX_IMAGE1, n)] = i1;
	S.bp[BP_TX(BP_TX_IMAGE2, n)] = i2;
	S.bp[BP_TX(BP_TX_IMAGE3, n)] = pa >> 5;
	S.bp[BP_TX(BP_TX_TLUT, n)] = tl;
}

//8 tev stages , stage i samples map i
static void use_all()
{
	S.bp[BP_GENMODE] = 7 << 10;
	for (u32 i = 0; i < 4; i++)
		S.bp[BP_TEV_ORDER + i] = (i * 2) | 1 << 6 | (i * 2 + 1) << 12 | 1 << 18;
}

//runs the queued probes on the gpu , the sw result of probe i -> want , the gpu's -> ob
static void run()
{
	for (u32 i = 0; i < np; i++)
	{
		u32* t = tb + i * 10;
		t[0] = pr[i].map;
		t[1] = pr[i].mask;
		for (u32 k = 0; k < 4; k++)
		{
			t[2 + k * 2] = (u32)pr[i].st[k][0];
			t[3 + k * 2] = (u32)pr[i].st[k][1];
		}
	}
	wg_write(WG_B_TILE, WG_TL_IDX * 4, tb, np * 40);
	u32 prm[2] = { np, 0 };
	wg_run(pp, prm, 2, (np + 63) / 64, 1, 1);
	wg_read(WG_B_OUT, 0, ob, np * 16);
}

static u32 px(const u8* c)
{
	return c[0] | c[1] << 8 | c[2] << 16 | (u32)c[3] << 24;
}

//the queued probes against tex_sample , false : a mismatch (reported)
static bool check(const char* what)
{
	run();
	bool ok = true;
	for (u32 i = 0; i < np && ok; i++)
	{
		u8 o[4][4];
		memset(o, 0, sizeof(o));
		tex_sample(ctx, pr[i].map, pr[i].st, pr[i].mask, o);
		for (u32 k = 0; k < 4; k++)
			if (ob[i * 4 + k] != px(o[k]))
			{
				printf("FAIL gx_wgpu_tex %s : probe %u pixel %u map %u st %d,%d sw 0x%08X webgpu 0x%08X\n", what, i, k, pr[i].map,
				       pr[i].st[k][0], pr[i].st[k][1], px(o[k]), ob[i * 4 + k]);
				fails++;
				ok = false;
				break;
			}
	}
	np = 0;
	return ok;
}

static void quad(u32 m, u32 mask, s32 s, s32 t, s32 dsx, s32 dtx, s32 dsy, s32 dty)
{
	probe* p = &pr[np++];
	p->map = m;
	p->mask = mask;
	s32 st[4][2] = { { s, t }, { s + dsx, t + dtx }, { s + dsy, t + dty }, { s + dsx + dsy, t + dtx + dty } };
	memcpy(p->st, st, sizeof(st));
}

static const u32 fmts[] = { TF_I4, TF_I8, TF_IA4, TF_IA8, TF_RGB565, TF_RGB5A3, TF_RGBA8, TF_CI4, TF_CI8, TF_CI14X2, TF_CMPR };
#define NFMT (sizeof(fmts) / sizeof(fmts[0]))

//a random palette of 16384 entries at tmem 0x80000 + (ofs << 9) (0x380 , 0x3C0 : 0xF0000 , 0xF8000)
static void rnd_tlut(u32 ofs)
{
	fill(TLUT, 0x8000);
	tlut(TLUT, ofs, 0x8000);
}

static void t_decode()
{
	static u8 want[64 * 64 * 4];
	u32 ncase = 0;
	for (u32 fi = 0; fi < NFMT; fi++)
	{
		u32 fmt = fmts[fi];
		for (u32 tf = 0; tf < (tex_fmt_ci(fmt) ? 4u : 1u); tf++)
			for (u32 r = 0; r < 4; r++)
			{
				u32 w = r == 0 ? 64 : 1 + rnd() % 64, h = r == 0 ? 64 : 1 + rnd() % 64;
				fill(TEX, tex_level_bytes(fmt, w, h));
				if (tex_fmt_ci(fmt))
					rnd_tlut(0x3C0);
				op(BP_TEX_INVAL);
				memset(S.bp, 0, sizeof(S.bp));
				use_all();
				map(0, 0, 0, fmt, w, h, TEX, 0x3C0 | tf << 10);
				state();
				tex_decode_rgba(fmt, TEX, w, h, tf, TEX_TLUT_BASE + (0x3C0 << 9), want);
				for (u32 y = 0; y < h; y++)
					for (u32 x = 0; x < w; x++)
						quad(0, 1, (x << 7) + 64, (y << 7) + 64, 0, 0, 0, 0);
				run();
				for (u32 i = 0; i < w * h; i++)
					if (ob[i * 4] != px(want + i * 4))
					{
						printf("FAIL gx_wgpu_tex decode fmt %X tlut %u %ux%u texel %u,%u sw 0x%08X webgpu 0x%08X\n", fmt, tf, w, h, i % w, i / w,
						       px(want + i * 4), ob[i * 4]);
						fails++;
						break;
					}
				np = 0;
				ncase++;
			}
	}
	printf("gx_wgpu_tex : decode %u cases\n", ncase);
}

//random map n , ram or preloaded (the preload done here , both sides)
static void rnd_map(u32 n)
{
	u32 fmt = fmts[rnd() % NFMT];
	u32 lw = rnd() % 8, lh = rnd() % 8;
	u32 w = rnd() & 1 ? 1 << lw : 1 + rnd() % (1 << lw), h = rnd() & 1 ? 1 << lh : 1 + rnd() % (1 << lh);
	u32 m0 = (rnd() & 15) | (rnd() & 1) << 4 | (rnd() & 7) << 5 | (rnd() & 1) << 8 | (rnd() & 0xFF) << 9;
	u32 m1 = (rnd() % 0x60) | (rnd() % 0xC0) << 8;
	if (rnd() % 4 == 0)
		m1 = (m1 & 0xFF00) | 0xA0;//min > max
	u32 tl = (rnd() & 1 ? 0x380 : 0x3C0) | (rnd() % 4) << 10;
	//all the levels a map can reach
	u32 bytes = 0;
	for (u32 l = 0; l < 11; l++)
		bytes += tex_level_bytes(fmt, w >> l ? w >> l : 1, h >> l ? h >> l : 1);
	if (n < 7 && rnd() % 4 == 0 && bytes <= 0x10000)
	{
		//preloaded : even at 0x10000 * n , odd at 0x80000 + 0x10000 * n (the palettes above)
		u32 even = 0x10000 * n, odd = 0x80000 + 0x10000 * n;
		fill(PRE, bytes);
		S.bp[BP_PRELOAD_ADDR] = PRE >> 5;
		S.bp[BP_PRELOAD_EVEN] = even >> 5;
		S.bp[BP_PRELOAD_ODD] = odd >> 5;
		S.bp[BP_PRELOAD] = (fmt == TF_RGBA8 ? bytes / 64 | 3 << 15 : bytes / 32 | (rnd() % 4) << 15);
		op(BP_PRELOAD);
		map(n, m0, m1, fmt, w, h, 0, tl, even >> 5 | 1 << 21, odd >> 5);
		return;
	}
	u32 pa = TEX + n * 0x40000 + (rnd() % 64) * 32;
	if (rnd() % 16 == 0)
		pa = RAM_SIZE - 32 * (1 + rnd() % 64);//levels past the end of ram
	else
		fill(pa, bytes);
	map(n, m0, m1, fmt, w, h, pa, tl);
}

static s32 rcoord(u32 big)
{
	if (rnd() % 32 == 0)
		return (s32)(rnd() % (2 << 24)) - (1 << 24);
	return (s32)(rnd() % (big << 8)) - (s32)(big << 7);
}

static void t_sample()
{
	u32 nz = 0, tot = 0;
	for (u32 round = 0; round < 48; round++)
	{
		memset(S.bp, 0, sizeof(S.bp));
		use_all();
		rnd_tlut(0x380);
		rnd_tlut(0x3C0);
		op(BP_TEX_INVAL);
		for (u32 n = 0; n < 8; n++)
			rnd_map(n);
		S.bp[BP_FIELD_MODE] = rnd() & 3;
		state();
		for (u32 i = 0; i < MAXP; i++)
		{
			u32 m = rnd() & 7;
			u32 big = 1 << (rnd() % 12);
			s32 s = rcoord(big), t = rcoord(big);
			//derivatives from 1/16 to 256 texels , any direction
			s32 sc = 1 << (rnd() % 13);
			s32 d[4];
			for (u32 k = 0; k < 4; k++)
				d[k] = (s32)(rnd() % (2 * sc + 1)) - sc;
			if (rnd() % 16 == 0)
				d[0] = d[1] = d[2] = d[3] = 0;
			quad(m, rnd() & 15, s, t, d[0], d[1], d[2], d[3]);
		}
		run();
		for (u32 i = 0; i < np * 4; i++)
			nz += ob[i] != 0;
		tot += np * 4;
		if (!check("sample"))
			break;
	}
	printf("gx_wgpu_tex : sample %u texels , %u non zero\n", tot, nz);
	CHECK(nz > tot / 4);
}

static void one(u32 m, const char* what)
{
	quad(m, 15, 300, 200, 40, 0, 0, 40);
	quad(m, 15, 1000, 900, 128, 0, 0, 128);
	check(what);
}

static void t_cache()
{
	memset(S.bp, 0, sizeof(S.bp));
	use_all();
	op(BP_TEX_INVAL);
	//cpu writes : stale until invalidated
	fill(TEX, 2048);
	map(0, 0, 0, TF_RGBA8, 16, 16, TEX, 0);
	state();
	one(0, "cache first");
	u32 first = ob[0];
	fill(TEX, 2048);
	state();
	one(0, "cache stale");
	CHECK_EQ(ob[0], first);
	op(BP_TEX_INVAL);
	state();
	one(0, "cache inval");
	//efb copy writes : only the overlapping slots
	fill(TEX, 2048);
	tex_ram_written(TEX + 1024 + 2048, 64);
	wg_tc_ram_written(TEX + 1024 + 2048, 64);
	state();
	one(0, "cache copy apart");
	tex_ram_written(TEX + 2047, 1);
	wg_tc_ram_written(TEX + 2047, 1);
	state();
	one(0, "cache copy over");
	//a map that fits its cache regions (32 kb each) : stale over a copy too , until BP_TEX_INVAL
	map(0, 0, 0, TF_RGBA8, 16, 16, TEX, 0, 3 << 15, 3 << 15);
	state();
	one(0, "cache fit");
	first = ob[0];
	fill(TEX, 2048);
	tex_ram_written(TEX, 2048);
	wg_tc_ram_written(TEX, 2048);
	state();
	one(0, "cache fit copy");
	CHECK_EQ(ob[0], first);
	//kept up to the next xfb copy (choice : the wii's lines stay until evicted)
	tex_xfb_copied();
	wg_tc_xfb_copied();
	state();
	one(0, "cache fit xfb");
	CHECK(ob[0] != first);
	op(BP_TEX_INVAL);
	map(0, 0, 0, TF_RGBA8, 16, 16, TEX, 0);
	state();
	one(0, "cache fit inval");
	//tlut loads : ci textures change , ram is reread
	fill(TEX, 2048);
	rnd_tlut(0x40);
	op(BP_TEX_INVAL);
	map(1, 0, 0, TF_CI8, 16, 16, TEX, 0x40 | TL_RGB5A3 << 10);
	state();
	one(1, "cache ci");
	//(sw decodes at the first sample , the gpu side when the state is made : sample every map once before
	//ram changes w/o an invalidate)
	one(0, "cache ci 0");
	fill(TEX, 2048);
	rnd_tlut(0x40);
	state();
	one(1, "cache tlut load");
	one(0, "cache tlut other");
	//a full tc : 1mb textures until it compacts (> 102mb allocated , < TEX_BUDGET live) , some dropped in
	//between , stale bytes survive
	fill(TEX + 0x100000, 0x100000);
	map(2, 0, 0, TF_RGBA8, 512, 512, TEX + 0x100000, 0);
	state();
	one(2, "cache big");
	fill(TEX + 0x100000, 0x100000);//stale from here
	for (u32 i = 0; i < 120; i++)
	{
		u32 pa = 0x00100000 + (i % 16) * 0x100000 + (i / 16) * 0x8000;
		if (pa >= TEX && pa < TEX + 0x200000)
			pa += 0x400000;
		fill(pa, 0x100000);
		map(3, 0, 0, TF_RGBA8, 512, 512, pa, 0);
		state();
		one(3, "cache fill");
		if (i % 3 == 0)
		{
			tex_ram_written(pa, 1);
			wg_tc_ram_written(pa, 1);
		}
	}
	state();
	one(2, "cache compacted");
	one(0, "cache compacted 0");
	op(BP_TEX_INVAL);
	state();
	one(2, "cache compacted inval");
	//a tlut load over a preloaded i8 texture (odd half)
	memset(S.bp, 0, sizeof(S.bp));
	use_all();
	fill(PRE, 0x1000);
	S.bp[BP_PRELOAD_ADDR] = PRE >> 5;
	S.bp[BP_PRELOAD_EVEN] = 0x90000 >> 5;
	S.bp[BP_PRELOAD] = 32;
	op(BP_PRELOAD);
	map(5, 0, 0, TF_I8, 32, 32, 0, 0, 1 << 21 | (0x90000 >> 5), 0);
	state();
	one(5, "cache pre");
	fill(TLUT, 0x1000);
	tlut(TLUT, (0x90000 - 0x80000) >> 9, 0x400);
	state();
	one(5, "cache pre after tlut");
	//a preload over the palette of a cached ci8 ram texture
	op(BP_TEX_INVAL);
	fill(TEX, 2048);
	rnd_tlut(0x40);
	map(6, 0, 0, TF_CI8, 16, 16, TEX, 0x40 | TL_RGB565 << 10);
	state();
	one(6, "cache ci pre");
	fill(PRE, 0x8000);
	S.bp[BP_PRELOAD_ADDR] = PRE >> 5;
	S.bp[BP_PRELOAD_EVEN] = (0x80000 + (0x40 << 9)) >> 5;
	S.bp[BP_PRELOAD] = 0x8000 / 32;
	op(BP_PRELOAD);
	state();
	one(6, "cache ci after preload");
	//40 live 1mb textures (more than the old 32mb tc held) , all sampled
	memset(S.bp, 0, sizeof(S.bp));
	use_all();
	op(BP_TEX_INVAL);
	fill(TEX, 0x200000);
	for (u32 i = 0; i < 40; i++)
	{
		map(4, 0, 0, TF_RGBA8, 512, 512, TEX + i * 32, 0);
		state();
		one(4, "cache many live");
	}
	//sw's budget drop : a stale texture , then 4mb (decoded) i4 maps until sw drops its cache , both reread
	op(BP_TEX_INVAL);
	fill(PRE, 2048);
	map(0, 0, 0, TF_RGBA8, 16, 16, PRE, 0);
	state();
	one(0, "cache budget first");
	u32 old = ob[0];
	fill(PRE, 2048);//no invalidate
	fill(TEX, 0x100000);
	for (u32 i = 0; i < 30; i++)
	{
		map(1, 0, 0, TF_I4, 1024, 1024, TEX + i * 32, 0);
		state();
		one(1, "cache budget fill");
	}
	state();
	one(0, "cache budget reread");
	CHECK(ob[0] != old);
}

static int gx_wgpu_tex_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_wgpu_tex : sw backend not active , skipped\n");
		return 0;
	}
	u64 t0 = plat_time_us();
	if (!gx_be_webgpu.init())
	{
		gx_be_webgpu.term();
		if (!wg_no_adapter)
		{
			printf("gx_wgpu_tex : webgpu init failed\n");
			return 1;
		}
		printf("gx_wgpu_tex : no adapter , skipped\n");
		return 0;
	}
	pp = wg_pipeline("tex_probe");
	ctx = tex_create();
	pr = (probe*)malloc(MAXP * sizeof(probe));
	tb = (u32*)malloc(MAXP * 40);
	ob = (u32*)malloc(MAXP * 16);
	CHECK(pp != 0);
	if (pp && ctx && pr && tb && ob)
	{
		gx_be_webgpu.reset();
		tex_reset();
		memset(&S, 0, sizeof(S));
		np = 0;
		rs = 0x2468ACE1;
		u64 t1 = plat_time_us();
		t_decode();
		u64 t2 = plat_time_us();
		t_sample();
		u64 t3 = plat_time_us();
		t_cache();
		printf("gx_wgpu_tex : init %u ms , decode %u ms , sample %u ms , cache %u ms\n", (u32)((t1 - t0) / 1000),
		       (u32)((t2 - t1) / 1000), (u32)((t3 - t2) / 1000), (u32)((plat_time_us() - t3) / 1000));
	}
	free(pr);
	free(tb);
	free(ob);
	if (ctx)
		tex_destroy(ctx);
	CHECK(!gx_be_failed);
	gx_be_webgpu.term();
	gc_reset(0x80003100);
	return fails;
}
#else
static int gx_wgpu_tex_tests()
{
	printf("gx_wgpu_tex : not built (NGC_GX_WEBGPU=OFF) , skipped\n");
	return 0;
}
#endif
UNIT_TEST(gx_wgpu_tex, gx_wgpu_tex_tests);
