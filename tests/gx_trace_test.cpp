//sw trace helpers (sw/sw_trace.cpp) : tex_taps_get gives the texels tex_sample reads (random bytes in ram /
//tmem , nearest : the sampled value is the byte(s) at the tap , linear : between the 4 taps' values ,
//trilinear : 8 taps) over formats , wraps , sizes w/ partial blocks , mips ; tev_fetch_plan's slots and
//dependent fetch marks
#include "unit.h"
#include "gx_util.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/gx/tev/tev.h"
#include "gc/mem/gmem.h"

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define TEX 0x00500000

static u32 rs = 0x1234567;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}

static gx_snap snap;
static tex_ctx* ctx;

static u8 tap_byte(bool tmem, u32 a)
{
	if (!tmem)
		return g_r8(a);
	return (u8)(tex_tmem[(a & TEX_TMEM_MASK) >> 2] >> (24 - (a & 3) * 8));
}

//fmt w x h , mode0/1 , i1 (tmem) ; n random quads
static void run(u32 fmt, u32 w, u32 h, u32 m0, u32 m1, u32 i1, u32 n)
{
	snap.bp[BP_TX_MODE0] = m0;
	snap.bp[BP_TX_MODE1] = m1;
	snap.bp[BP_TX_IMAGE0] = (w - 1) | (h - 1) << 10 | fmt << 20;
	snap.bp[BP_TX_IMAGE1] = i1;
	snap.bp[BP_TX_IMAGE2] = 0;
	snap.bp[BP_TX_IMAGE3] = TEX >> 5;
	snap.seq++;
	tex_setup(ctx, &snap);
	bool tmem = (i1 >> 21) & 1;
	for (u32 k = 0; k < n; k++)
	{
		s32 s = (s32)(rnd() % (w * 6 << GX_TC_FRAC)) - (s32)(w * 3 << GX_TC_FRAC);
		s32 t = (s32)(rnd() % (h * 6 << GX_TC_FRAC)) - (s32)(h * 3 << GX_TC_FRAC);
		//derivatives up to 8 texels : lods 0-3
		s32 d = (s32)(rnd() % (8 << GX_TC_FRAC));
		s32 st[4][2] = { { s, t }, { s + d, t }, { s, t + d / 2 }, { s + d, t + d / 2 } };
		u32 mask = rnd() & 15;
		u8 o[4][4];
		tex_sample(ctx, 0, st, mask, o);
		tex_taps tp;
		tex_taps_get(ctx, 0, st, mask, &tp);
		CHECK(!(tp.flags & TEX_TAP_NONE));
		CHECK_EQ(!!(tp.flags & TEX_TAP_TMEM), tmem);
		u32 per = (tp.flags & TEX_TAP_LIN ? 4 : 1) * (tp.flags & TEX_TAP_TRI ? 2 : 1);
		u32 np = (mask & 1) + (mask >> 1 & 1) + (mask >> 2 & 1) + (mask >> 3 & 1);
		CHECK_EQ(tp.n, np * per);
		u32 j = 0;
		for (u32 i = 0; i < 4 && tp.n == np * per; i++)
		{
			if (!(mask >> i & 1))
				continue;
			const u32* a = tp.a + j;
			j += per;
			if (per == 1)
			{
				if (fmt == TF_I8)
					CHECK_EQ(o[i][0], tap_byte(tmem, a[0]));
				else if (fmt == TF_IA8)
				{
					CHECK_EQ(o[i][3], tap_byte(tmem, a[0]));
					CHECK_EQ(o[i][0], tap_byte(tmem, a[0] + 1));
				}
				else if (fmt == TF_RGBA8)
				{
					CHECK_EQ(o[i][3], tap_byte(tmem, a[0]));
					CHECK_EQ(o[i][0], tap_byte(tmem, a[0] + 1));
					CHECK_EQ(o[i][1], tap_byte(tmem, a[0] + 32));
					CHECK_EQ(o[i][2], tap_byte(tmem, a[0] + 33));
				}
				else if (fmt == TF_I4)
				{
					u8 b = tap_byte(tmem, a[0]);
					CHECK(o[i][0] == (b >> 4) * 17 || o[i][0] == (b & 15) * 17);
				}
			}
			else if (fmt == TF_I8)
			{
				//a weighted mean of the taps' values
				u32 lo = 255, hi = 0;
				for (u32 q = 0; q < per; q++)
				{
					u32 v = tap_byte(tmem, a[q]);
					lo = v < lo ? v : lo;
					hi = v > hi ? v : hi;
				}
				CHECK(o[i][0] >= lo && o[i][0] <= hi);
			}
		}
	}
}

#define MIN(f) ((f) << 5)
#define LOD(lo, hi) ((lo) | (hi) << 8)

static void t_taps()
{
	for (u32 i = 0; i < 0x40000; i++)
		g_w8(TEX + i, (u8)rnd());
	tex_invalidate(&snap);
	static const u32 fmts[4] = { TF_I8, TF_IA8, TF_RGBA8, TF_I4 };
	for (u32 f = 0; f < 4; f++)
	{
		//nearest , clamp / repeat / mirror , power of 2 and odd sizes
		run(fmts[f], 32, 16, 0, 0, 0, 2000);
		run(fmts[f], 20, 13, 1 | 2 << 2, 0, 0, 2000);
		run(fmts[f], 64, 64, 2 | 1 << 2, 0, 0, 2000);
		//nearest mips , 4 levels
		run(fmts[f], 64, 32, MIN(1), LOD(0, 48), 0, 4000);
	}
	//linear , linear mips (trilinear)
	run(TF_I8, 32, 32, 1 << 4 | MIN(4) | 1 | 1 << 2, 0, 0, 2000);
	run(TF_I8, 64, 64, 1 << 4 | MIN(6), LOD(0, 48), 0, 4000);
	//tmem : preload 16 lines at tmem 0x4000 , i8 32x16
	snap.bp[BP_PRELOAD_ADDR] = TEX >> 5;
	snap.bp[BP_PRELOAD_EVEN] = 0x4000 >> 5;
	snap.bp[BP_PRELOAD_ODD] = 0;
	snap.bp[BP_PRELOAD] = 16;
	tex_preload(&snap);
	run(TF_I8, 32, 16, 1 | 1 << 2, 0, 0x4000 >> 5 | 1 << 21, 2000);
	run(TF_I8, 32, 16, 1 << 4 | 1 | 1 << 2, 0, 0x4000 >> 5 | 1 << 21, 2000);
	//rgba8 split preload : a r even , g b odd
	snap.bp[BP_PRELOAD_EVEN] = 0x8000 >> 5;
	snap.bp[BP_PRELOAD_ODD] = 0x80000 >> 5;
	snap.bp[BP_PRELOAD] = 16 | 3 << 15;
	tex_preload(&snap);
	snap.bp[BP_TX_IMAGE2] = 0x80000 >> 5;
	//the tmem rgba8 g b halves are at the odd address , not + 32 : only the a r byte is checked here
	snap.bp[BP_TX_MODE0] = 0;
	snap.bp[BP_TX_MODE1] = 0;
	snap.bp[BP_TX_IMAGE0] = 15 | 15 << 10 | TF_RGBA8 << 20;
	snap.bp[BP_TX_IMAGE1] = 0x8000 >> 5 | 1 << 21;
	snap.seq++;
	tex_setup(ctx, &snap);
	for (u32 k = 0; k < 500; k++)
	{
		s32 s = (s32)(rnd() % (16 << GX_TC_FRAC)), t = (s32)(rnd() % (16 << GX_TC_FRAC));
		s32 st[4][2] = { { s, t }, { s, t }, { s, t }, { s, t } };
		u8 o[4][4];
		tex_sample(ctx, 0, st, 1, o);
		tex_taps tp;
		tex_taps_get(ctx, 0, st, 1, &tp);
		CHECK_EQ(tp.n, 1);
		CHECK(tp.flags & TEX_TAP_TMEM);
		u32 a = tp.a[0];
		CHECK_EQ(o[0][3], tap_byte(true, a));
		CHECK_EQ(o[0][0], tap_byte(true, a + 1));
		CHECK_EQ(o[0][1], tap_byte(true, a - 0x8000 + 0x80000));
		CHECK_EQ(o[0][2], tap_byte(true, a - 0x8000 + 0x80001));
	}
	//a bad format : no taps
	snap.bp[BP_TX_IMAGE0] = 7 | 7 << 10 | 0x7 << 20;
	snap.seq++;
	tex_setup(ctx, &snap);
	s32 st[4][2] = {};
	tex_taps tp;
	tex_taps_get(ctx, 0, st, 15, &tp);
	CHECK(tp.flags & TEX_TAP_NONE);
	CHECK_EQ(tp.n, 0);
}

static void t_plan()
{
	tev_ctx* t = tev_create();
	gx_snap s;
	memset(&s, 0, sizeof(s));
	//4 tev stages , 2 ind stages ; stage 0 offset from ind 1 (matrix 1) , 1 add prev , 2 no texture , 3 plain
	s.bp[BP_GENMODE] = 3 << 10 | 2 << 16;
	s.bp[BP_IND_REF] = 5 | 1 << 3 | 6 << 6 | 2 << 9;
	s.bp[BP_IND_CMD + 0] = 1 | 1 << 9;
	s.bp[BP_IND_CMD + 1] = 1 << 20;
	s.bp[BP_IND_CMD + 3] = 1 << 20;
	s.bp[BP_TEV_ORDER + 0] = (1 | 2 << 3 | 1 << 6) | (3 | 1 << 6) << 12;
	s.bp[BP_TEV_ORDER + 1] = 0 | (4 | 4 << 3 | 1 << 6) << 12;
	tev_setup(t, &s);
	tev_fetch f[TEV_FETCH_MAX];
	u32 n = tev_fetch_plan(t, f);
	CHECK_EQ(n, 5);
	CHECK(f[0].ind && f[0].idx == 0 && f[0].map == 5 && f[0].coord == 1);
	CHECK(f[1].ind && f[1].idx == 1 && f[1].map == 6 && f[1].coord == 2);
	CHECK(!f[2].ind && f[2].idx == 0 && f[2].map == 1 && f[2].coord == 2 && f[2].dep && f[2].bt == 1);
	CHECK(!f[3].ind && f[3].idx == 1 && f[3].map == 3 && f[3].dep);
	//stage 2 (no texture) breaks the add prev chain : stage 3 adds stage 2's plain coordinate
	CHECK(!f[4].ind && f[4].idx == 3 && f[4].map == 4 && f[4].coord == 4 && !f[4].dep);
	//alpha test : always/always and , never pass , greater or
	s.bp[BP_ALPHA_TEST] = 7 << 16 | 7 << 19;
	tev_setup(t, &s);
	CHECK(!tev_atest_kills(t));
	s.bp[BP_ALPHA_TEST] = 4 << 16 | 7 << 19 | 1 << 22;
	tev_setup(t, &s);
	CHECK(!tev_atest_kills(t));
	s.bp[BP_ALPHA_TEST] = 4 << 16 | 7 << 19;
	tev_setup(t, &s);
	CHECK(tev_atest_kills(t));
	tev_destroy(t);
}

static int gx_trace_tests()
{
	fails = 0;
	gxt_mode(true);
	memset(&snap, 0, sizeof(snap));
	ctx = tex_create();
	t_taps();
	tex_destroy(ctx);
	t_plan();
	return fails;
}

UNIT_TEST(gx_trace, gx_trace_tests);
