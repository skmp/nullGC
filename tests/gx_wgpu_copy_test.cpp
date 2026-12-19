//gx webgpu efb copies vs the sw golden model (NGC_GX_WEBGPU builds w/ an adapter , skipped otherwise) :
//random efb contents (every format , z) , then random BP_COPY ops through both backends on the same guest ram
//window : to the xfb (y scale , gamma , clamp bits , filters) and to every texture format (+ invalid ones , z
//sources , intensity , 2x box) , odd/off efb source rects , strides narrower/wider than a row , destinations
//running off the end of ram , clear w/ update masks . the written ram , the efb (clear) and the copy output
//handed to the tc (wg_copy_out) must match byte for byte , the ring (bytes outside the rect) carried from copy to
//copy , field modes , odd x ; pokes between copies , peeks in every format and alpha read mode
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gc_context.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/mem/gmem.h"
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

static gx_snap S;
static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq++;
}

#define WIN (4 << 20)
static u8 *pat, *rsw, *rwg;
static u32* wfb;

static bool efb_same(const char* what, u32 k)
{
	wg_fb_copy(wfb);
	for (u32 i = 0; i < WG_FB_WORDS; i++)
		if (wfb[i] != sw_efb[i])
		{
			u32 p = i % (GX_EFB_W * GX_EFB_H);
			printf("FAIL gx_wgpu_copy %s %u : efb %s %u,%u sw 0x%06X webgpu 0x%06X\n", what, k, i >= GX_EFB_W * GX_EFB_H ? "z" : "color",
			       p % GX_EFB_W, p / GX_EFB_W, sw_efb[i], wfb[i]);
			fails++;
			return false;
		}
	return true;
}

//random efb : smooth-ish gradients + noise , so the filters and box see varied neighbours
static void efb_fill()
{
	u32 m = rnd() & 0xFFFFFF, sx = rnd() % 5, sy = rnd() % 5;
	for (u32 y = 0; y < GX_EFB_H; y++)
		for (u32 x = 0; x < GX_EFB_W; x++)
		{
			u32 i = y * GX_EFB_W + x;
			u32 g = ((x << sx) + (y << sy)) * 0x010203;
			sw_efb[i] = ((rnd() & 3) ? g ^ (rnd() & m & 0x0F0F0F) : rnd()) & 0xFFFFFF;
			sw_efb[SW_EFB_PIX + i] = ((rnd() & 3) ? g * 7 + (rnd() & 0xFF) : rnd()) & 0xFFFFFF;
		}
	wg_write(WG_B_FB, 0, sw_efb, WG_FB_BYTES);
	wg_fb_dirty();
}

//the guest bytes one ram window
static void ram_get(u32 pa, u8* d)
{
	g_copy_out(d, pa, pa + WIN > RAM_SIZE ? RAM_SIZE - pa : WIN);
}

static void ram_put(u32 pa, const u8* s)
{
	g_copy_in(pa, s, pa + WIN > RAM_SIZE ? RAM_SIZE - pa : WIN);
}

//tc hand off check : bytes the copy module offers for a row must be the bytes it wrote
static u32 n_out;
static void out_check(u32 pa, u32 n)
{
	u32 ofs;
	if (!wg_copy_out(pa, n, &ofs))
		return;
	static u8 b[2048];
	u8 r[2048];
	if (n > sizeof(b))
		n = sizeof(b);
	wg_read(WG_B_OUT, ofs, b, n);
	g_copy_out(r, pa, n);
	n_out++;
	if (memcmp(b, r, n) != 0)
	{
		printf("FAIL gx_wgpu_copy wg_copy_out 0x%08X (%u bytes) , out ofs %u differs from ram\n", pa, n, ofs);
		fails++;
	}
}

static void t_copy()
{
	pat = (u8*)malloc(WIN);
	rsw = (u8*)malloc(WIN);
	rwg = (u8*)malloc(WIN);
	wfb = (u32*)malloc(WG_FB_BYTES);
	memset(&S, 0, sizeof(S));
	gx_be_webgpu.reset();
	efb_fill();
	//the same ring in both (random : the bytes outside the rect read it)
	u8 ring[SW_RING_BYTES];
	for (u32 i = 0; i < SW_RING_BYTES; i++)
		ring[i] = (u8)rnd();
	sw_copy_ring(0, ring);
	wg_copy_ring(ring);
	u32 nx = 0, nt = 0, nc = 0, nch = 0, bad = 0;
	for (u32 k = 0; k < 400 && !bad; k++)
	{
		if (k % 40 == 0)
			efb_fill();
		//every 25th : an xfb copy of many lines (y scale 1-8 , a narrow stride) , chunked through the out buffer
		bool big = k % 25 == 24;
		bool xfb = big || (rnd() % 3) == 0;
		u32 fmt = rnd() % 4;
		bp(BP_PE_CTRL, fmt | (rnd() % 8) << 3 | (rnd() & 1) << 6);
		//source rect : mostly inside , some hanging off the efb , sizes 1 .. 1024
		u32 x0 = rnd() % 8 ? rnd() % 640 : rnd() & 0x3FF, y0 = rnd() % 8 ? rnd() % 528 : rnd() & 0x3FF;
		u32 w = rnd() % 4 == 0 ? 1 + rnd() % 8 : 1 + rnd() % (rnd() % 4 ? 128 : 1024);
		u32 h = rnd() % 4 == 0 ? 1 + rnd() % 8 : 1 + rnd() % (rnd() % 4 ? 96 : 1024);
		if (big)
			w = 400 + rnd() % 240, h = 20 + rnd() % 40;
		bp(BP_COPY_SRC, x0 | y0 << 10);
		bp(BP_COPY_SIZE, (w - 1) | (h - 1) << 10);
		if (rnd() & 1)
		{
			bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
			bp(BP_COPY_FILTER1, 21);
		}
		else
		{
			bp(BP_COPY_FILTER0, rnd());
			bp(BP_COPY_FILTER1, rnd() & 0x3FFFF);
		}
		bp(BP_COPY_YSCALE, big ? 1 + rnd() % 8 : rnd() % 4 == 0 ? rnd() & 0x1FF
		                                                        : 128 + rnd() % 200);
		bp(BP_CLEAR_AR, rnd());
		bp(BP_CLEAR_GB, rnd());
		bp(BP_CLEAR_Z, rnd());
		bp(BP_BLEND, (rnd() & 3) << 3);
		bp(BP_ZMODE, (rnd() & 1) | (rnd() % 8) << 1 | (rnd() & 1) << 4);
		u32 tf = rnd() % 16 == 0 ? rnd() & 15 : rnd() % 13;
		u32 ctrl = (rnd() & 3) | (tf & 7) << 4 | (tf >> 3) << 3 | (rnd() & 3) << 7 | (rnd() & 1) << 9 | (rnd() & 1) << 10 | (rnd() % 3 == 0) << 11 | (rnd() & 3) << 12 | (u32)xfb << 14 | (rnd() & 3) << 15;
		//destination : a row stride from tight (or narrower) to wide , sometimes running off the end of ram
		u32 lb = xfb ? ((w + 15) & ~15u) * 2 : 32 * ((w + 7) / 4);
		u32 stride = rnd() % 4 == 0 ? rnd() & 0x3FF : (lb + 31) / 32 + rnd() % 4;
		if (big)
		{
			ctrl |= 1 << 10;
			stride = 1 + rnd() % 4;
		}
		u32 dst = rnd() % 10 == 0 ? RAM_SIZE - 32 * (1 + rnd() % 4096) : 0x00800000 + (rnd() % 0x1000) * 32;
		bp(BP_COPY_STRIDE, stride);
		bp(BP_COPY_DST, dst >> 5);
		bp(BP_COPY, ctrl);
		//the window both runs see : skip copies that would write past it (y scale , wide strides)
		u32 s = (ctrl >> 10) & 1 ? (S.bp[BP_COPY_YSCALE] ? S.bp[BP_COPY_YSCALE] : 256) : 256;
		u32 lines = xfb ? (h - 1) * 256 / s + 1 : (h + 1) / 2 + 1;
		if (!xfb && !((ctrl >> 9) & 1))
			lines = h;
		if ((u64)lines * stride * 32 + lb * 2 + 64 * 1024 > WIN)
			continue;
		u32 win = dst - (dst & 0xFFFF);
		for (u32 i = 0; i < WIN; i++)
			pat[i] = (u8)rnd();
		ram_put(win, pat);
		gx_be_sw.op(&S, BP_COPY);
		ram_get(win, rsw);
		ram_put(win, pat);
		gx_be_webgpu.op(&S, BP_COPY);
		ram_get(win, rwg);
		u32 n = win + WIN > RAM_SIZE ? RAM_SIZE - win : WIN;
		for (u32 i = 0; i < n; i++)
			if (rsw[i] != rwg[i])
			{
				printf("FAIL gx_wgpu_copy %u (%s tf %u fmt %u ctrl 0x%06X src %u,%u %ux%u stride %u dst 0x%08X) : ram 0x%08X sw 0x%02X webgpu 0x%02X\n",
				       k, xfb ? "xfb" : "tex", tf, fmt, ctrl, x0, y0, w, h, stride, dst, win + i, rsw[i], rwg[i]);
				fails++;
				bad++;
				break;
			}
		if (!efb_same("clear", k))
			bad++;
		if (xfb)
			nx++;
		else
			nt++;
		nc += (ctrl >> 11) & 1;
		nch += lines > WG_OUT_BYTES / lb;
		//pokes between copies (the next copy must see them)
		for (u32 i = rnd() % 4; i; i--)
		{
			u32 x = rnd() % GX_EFB_W, y = rnd() % GX_EFB_H, v = rnd();
			bool z = (rnd() & 1) != 0;
			gx_bp.bp[BP_PE_CTRL] = S.bp[BP_PE_CTRL];
			gx_be_sw.poke(x, y, z, v);
			gx_be_webgpu.poke(x, y, z, v);
		}
	}
	printf("gx_wgpu_copy : %u xfb , %u texture copies (%u chunked) , %u clears\n", nx, nt, nch, nc);
	CHECK(nch > 0);
	free(pat);
	free(rsw);
	free(rwg);
	pat = rsw = rwg = 0;
}

//tc hand off : texture copies w/ the tex module's view of the output (wg_copy_out) checked against ram
static void t_out()
{
	memset(&S, 0, sizeof(S));
	efb_fill();
	for (u32 k = 0; k < 16; k++)
	{
		u32 tf = k % 13, w = 1 + rnd() % 200, h = 1 + rnd() % 200;
		bp(BP_PE_CTRL, rnd() % 4);
		bp(BP_COPY_SRC, (rnd() % 400) | (rnd() % 300) << 10);
		bp(BP_COPY_SIZE, (w - 1) | (h - 1) << 10);
		bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
		bp(BP_COPY_FILTER1, 21);
		u32 bsz = tf == 6 ? 64 : 32, bw = (tf <= 2 || (tf >= 7 && tf <= 10)) ? 8 : 4;
		bp(BP_COPY_STRIDE, (w + bw - 1) / bw * bsz / 32 + rnd() % 3);
		bp(BP_COPY_DST, (0x00900000 + (rnd() % 0x800) * 32) >> 5);
		bp(BP_COPY, (tf & 7) << 4 | (tf >> 3) << 3);
		gx_be_webgpu.op(&S, BP_COPY);
		//the last chunk's rows are still in the out buffer : check them all
		u32 dst = S.bp[BP_COPY_DST] << 5, stride = (S.bp[BP_COPY_STRIDE] & 0x3FF) << 5;
		u32 lb = (w + bw - 1) / bw * bsz;
		for (u32 r = 0; r < 64; r++)
		{
			out_check(dst + r * stride, lb);
			if (lb > 32)
				out_check(dst + r * stride + 32, lb - 32);
		}
		//a byte range that is not a row's is refused
		u32 ofs;
		CHECK(!wg_copy_out(dst - 32, 32, &ofs));
	}
	CHECK(n_out > 0);
}

static void t_peek()
{
	u16 ar0 = gc_ctx()->pe.cfg[4];
	u32 pc0 = gx_bp.bp[BP_PE_CTRL];
	for (u32 i = 0; i < 256; i++)
	{
		gx_bp.bp[BP_PE_CTRL] = rnd() % 8;
		gc_ctx()->pe.cfg[4] = (u16)(rnd() % 4);
		u32 x = rnd() % GX_EFB_W, y = rnd() % GX_EFB_H, v = rnd();
		bool z = (rnd() & 1) != 0;
		if (i & 1)
		{
			gx_be_sw.poke(x, y, z, v);
			gx_be_webgpu.poke(x, y, z, v);
		}
		CHECK_EQ(gx_be_webgpu.peek(x, y, z), gx_be_sw.peek(x, y, z));
		if (rnd() % 8 == 0)
			gx_be_webgpu.sync();
	}
	gc_ctx()->pe.cfg[4] = ar0;
	gx_bp.bp[BP_PE_CTRL] = pc0;
	efb_same("peek/poke", 0);
}

static int gx_wgpu_copy_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_wgpu_copy : sw backend not active , skipped\n");
		return 0;
	}
	if (!gx_be_webgpu.init())
	{
		gx_be_webgpu.term();
		if (!wg_no_adapter)
		{
			printf("gx_wgpu_copy : webgpu init failed\n");
			return 1;
		}
		printf("gx_wgpu_copy : no adapter , skipped\n");
		return 0;
	}
	u64 t0 = plat_time_us();
	rs = 0x2468ACE1;
	t_copy();
	t_out();
	t_peek();
	printf("gx_wgpu_copy : %u ms\n", (u32)((plat_time_us() - t0) / 1000));
	free(wfb);
	wfb = 0;
	CHECK(!gx_be_failed);
	gx_be_webgpu.term();
	gc_reset(0x80003100);
	return fails;
}
#else
static int gx_wgpu_copy_tests()
{
	printf("gx_wgpu_copy : not built (NGC_GX_WEBGPU=OFF) , skipped\n");
	return 0;
}
#endif
UNIT_TEST(gx_wgpu_copy, gx_wgpu_copy_tests);
