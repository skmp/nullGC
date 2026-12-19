//webgpu efb copy module (wgsl/copy.wgsl) : BP_COPY as compute passes on the fb , sw/sw_copy.cpp's model (bit
//exact) . the output goes to the out buffer packed (an xfb line / a row of texture blocks after another) , is
//read back synchronously and written to guest ram a line/row at a time (the same lines/rows sw writes , it stops
//at the first one outside ram) before wg_copy returns ; texture rows then go to wg_tc_ram_written (the tex
//module drops the slots over them , the next use rereads ram like sw ; wg_copy_out , the out buffer view for a
//direct tc write , has no user yet) . the clear runs on the fb
//cost : a dispatch + a map round trip per copy (+ per 4mb of output) . later : deferred/batched readback (the
//cpu only sees copies at sync/vi scan out) , texture copies straight into tc w/o the readback
#include "wg.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/mem/gmem.h"

//prm words , wgsl/copy.wgsl CP_*
enum
{
	CP_FMT,
	CP_X0,
	CP_Y0,
	CP_X1,
	CP_Y1,
	CP_WP,
	CP_WC,
	CP_WN,
	CP_CT,
	CP_CB,
	CP_Z,
	CP_S,
	CP_INT,
	CP_PW,
	CP_H,
	CP_R0,
	CP_N,
	CP_BH,
	CP_NBX,
	CP_BSZ,
	CP_GAM,
	CP_XFB,
	CP_FM,
	CP_GW,
	CP_GH,
	CP_CW,
	CP_RW,
	CP_RH,
	CP_OX,
	CP_NTY,
	CP_F,//+ 7
	CP_F2 = CP_F + 7,
	CP_ZFN,
	CP_PRM,
};
#define CP_TF CP_S
#define CP_HALF CP_PW
#define CP_BW CP_H
#define CP_CV CP_S
#define CP_WM CP_INT
#define CP_ZW CP_PW
#define CP_ZV CP_H
#define CP_CH CP_R0
#define CP_CY CP_N

static WGPUComputePipeline p_grid, p_ring, p_xfb, p_tex, p_clear;
static u8* buf;
//the last copy's output in the out buffer : lines [o_r0 , o_r0 + o_n) of o_lb bytes , line i at o_dst + i o_stride
static u32 o_dst, o_stride, o_lb, o_r0, o_n;

bool wg_copy_init()
{
	p_grid = wg_pipeline("copy_grid");
	p_ring = wg_pipeline("copy_ring");
	p_xfb = wg_pipeline("copy_xfb");
	p_tex = wg_pipeline("copy_tex");
	p_clear = wg_pipeline("copy_clear");
	buf = (u8*)malloc(WG_OUT_BYTES);
	return p_grid && p_ring && p_xfb && p_tex && p_clear && buf;
}

void wg_copy_term()
{
	free(buf);
	buf = 0;
	p_grid = p_ring = p_xfb = p_tex = p_clear = 0;
	o_n = 0;
}

bool wg_copy_out(u32 pa, u32 n, u32* ofs)
{
	if (!o_n || o_stride < o_lb)
		return false;
	u32 d = pa - o_dst, i = d / o_stride, x = d % o_stride;
	if (i < o_r0 || i >= o_r0 + o_n || x + n > o_lb)
		return false;
	*ofs = (i - o_r0) * o_lb + x;
	return true;
}

//lines [0 , n) of lb bytes : dispatches (chunks of the out buffer) , readback , guest ram (+ tc for textures , sb : a
//texture strip's bytes)
static void run(WGPUComputePipeline p, u32* prm, u32 dst, u32 stride, u32 lb, u32 n, u32 gx, bool tex, u32 sb = 0)
{
	u32 per = WG_OUT_BYTES / lb;
	if (per > 65535)
		per = 65535;
	o_dst = dst;
	o_stride = stride;
	o_lb = lb;
	for (u32 r0 = 0; r0 < n; r0 += per)
	{
		u32 k = n - r0 < per ? n - r0 : per;
		prm[CP_R0] = r0;
		prm[CP_N] = k;
		wg_run(p, prm, CP_PRM, gx, k, 1);
		wg_read(WG_B_OUT, 0, buf, k * lb);
		o_r0 = r0;
		o_n = k;
		//texture rows narrower than the stride apart : in 16 pixel wide strips (sb bytes) , each top to bottom , the
		//last write stays (sw_copy.cpp ; strips run per chunk)
		for (u32 s0 = 0; tex && stride < lb && s0 < lb; s0 += sb)
			for (u32 i = 0; i < k; i++)
				g_copy_in(dst + (r0 + i) * stride + s0, buf + i * lb + s0, lb - s0 < sb ? lb - s0 : sb);
		for (u32 i = 0; i < k; i++)
		{
			u32 pa = dst + (r0 + i) * stride;
			if (!tex || stride >= lb)
				g_copy_in(pa, buf + i * lb, lb);
			if (tex)
				wg_tc_ram_written(pa, lb);
		}
	}
}

void wg_copy_ring(const u8* set)
{
	wg_write(WG_B_OUT, WG_OUT_RING, set, SW_RING_BYTES);
}

//the source grid (gw x gh , cw columns of the rect's rh lines computed , rw x rh in the rect) through the ring
static void grid(u32* prm, u32 gw, u32 gh, u32 cw, u32 rw, u32 rh)
{
	prm[CP_GW] = gw;
	prm[CP_GH] = gh;
	prm[CP_CW] = cw;
	prm[CP_RW] = rw;
	prm[CP_RH] = rh;
	prm[CP_NTY] = (gh + 15) >> 4;
	wg_run(p_grid, prm, CP_PRM, (cw + 15) / 16, (rh + 15) / 16, 1);
	wg_run(p_ring, prm, CP_PRM, 8, 1, 1);
}

static void copy_xfb(const gx_snap* st, u32 ctrl, u32* prm)
{
	const u32* bp = st->bp;
	u32 dst = (bp[BP_COPY_DST] << 5) & GX_PA_MASK;
	u32 stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = prm[CP_X1] - prm[CP_X0] + 1, h = prm[CP_Y1] - prm[CP_Y0] + 1;
	u32 s = 256;
	if ((ctrl >> 10) & 1)
	{
		s = bp[BP_COPY_YSCALE] & 0x1FF;
		if (!s)
			s = 256;
	}
	u32 oh = (h - 1) * 256 / s + 1, fm = (ctrl >> 12) & 3;
	u32 gw = (w + 15) & ~15u;
	prm[CP_XFB] = 1;
	grid(prm, gw, h, (w + 1) & ~1u, w, h);
	//field mode : 1 nothing , 2 / 3 the even / odd lines
	oh = fm == 1 ? 0 : fm ? (oh + 3 - fm) >> 1
	                      : oh;
	//sw stops at the first line outside ram
	u32 n = 0;
	while (n < oh && gx_ram_ok(dst + n * stride, gw * 2))
		n++;
	prm[CP_S] = s;
	prm[CP_FM] = fm;
	run(p_xfb, prm, dst, stride, gw * 2, n, (gw / 2 + 63) / 64, false);
	wg_tc_xfb_copied();
}

static void copy_tex(const gx_snap* st, u32 ctrl, u32* prm)
{
	const u32* bp = st->bp;
	bool z = prm[CP_Z] != 0;
	u32 tf = (ctrl >> 4) & 7;
	bool inten = !z && tf <= 3 && !((ctrl >> 3) & 1);
	bool half = (ctrl >> 9) & 1;
	u32 bw, bh, bpp;
	switch (tf)
	{
	case 0:
		bw = 8, bh = 8, bpp = 4;
		break;
	case 1:
	case 2:
	case 7:
		bw = 8, bh = 4, bpp = 8;
		break;
	case 6:
		bw = 4, bh = 4, bpp = 32;
		break;
	default:
		bw = 4, bh = 4, bpp = 16;
		break;
	}
	u32 dst = (bp[BP_COPY_DST] << 5) & GX_PA_MASK;
	u32 stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = prm[CP_X1] - prm[CP_X0] + 1, h = prm[CP_Y1] - prm[CP_Y0] + 1;
	u32 ow = half ? (w + 1) >> 1 : w, oh = half ? (h + 1) >> 1 : h;
	u32 nbx = (ow + bw - 1) / bw, nby = (oh + bh - 1) / bh;
	u32 bsz = bpp == 32 ? 64 : 32;
	//the grid : whole blocks (x 2 w/ the box filter)
	u32 gw = nbx * bw << half, gh = nby * bh << half;
	prm[CP_INT] = inten;
	grid(prm, gw, gh, w < gw ? w : gw, w < gw ? w : gw, h < gh ? h : gh);
	u32 n = 0;
	while (n < nby && gx_ram_ok(dst + n * stride, nbx * bsz))
		n++;
	prm[CP_TF] = tf;
	prm[CP_HALF] = half;
	prm[CP_BW] = bw;
	prm[CP_BH] = bh;
	prm[CP_NBX] = nbx;
	prm[CP_BSZ] = bsz;
	run(p_tex, prm, dst, stride, nbx * bsz, n, (nbx + 63) / 64, true, (bw < 16 ? 16 / bw : 1) * bsz);
}

static u32 clampu(s32 v, s32 hi)
{
	return (u32)(v < 0 ? 0 : v > hi ? hi
	                                : v);
}

static void copy_clear(const gx_snap* st, u32* prm)
{
	const u32* bp = st->bp;
	u8 c[4] = { (u8)bp[BP_CLEAR_AR], (u8)(bp[BP_CLEAR_GB] >> 8), (u8)bp[BP_CLEAR_GB], (u8)(bp[BP_CLEAR_AR] >> 8) };
	u32 fmt = prm[CP_FMT];
	u32 cm = fmt == SW_PF_RGBA6 ? 0xFFFFC0 : fmt == SW_PF_RGB565 ? 0xFFFF
	                                                             : 0xFFFFFF;
	u32 am = fmt == SW_PF_RGBA6 ? 0x3F : 0;
	u32 bm = bp[BP_BLEND];
	//from x & ~1 , a multiple of 4 wide , odd h : one more row , odd y : one above and below , sw_clear_row's shape
	//(rgb565_z16 : line pairs , no odd y rule)
	bool f2 = fmt == SW_PF_RGB565;
	u32 h = prm[CP_Y1] - prm[CP_Y0] + 1, oy = f2 ? 0 : prm[CP_Y0] & 1;
	prm[CP_X1] = clampu((s32)((prm[CP_X0] & ~1u) + ((prm[CP_X1] - prm[CP_X0]) | 3)), GX_EFB_W - 1);
	prm[CP_X0] &= ~1u;
	prm[CP_Y1] = clampu((s32)(prm[CP_Y1] + ((h & 1) | oy)), (f2 ? GX_F2_H : GX_EFB_H) - 1);
	prm[CP_CH] = h;
	prm[CP_CY] = prm[CP_Y0];
	prm[CP_Y0] -= oy;
	if (prm[CP_X0] >= GX_EFB_W || prm[CP_Y0] >= (f2 ? GX_F2_H : GX_EFB_H))
		return;
	prm[CP_CV] = sw_efb_enc(fmt, c);
	prm[CP_WM] = (((bm >> 3) & 1) ? cm : 0) | (((bm >> 4) & 1) ? am : 0);
	//the z : w/ the test and update bits , where it passes
	prm[CP_ZW] = (bp[BP_ZMODE] & 1) && ((bp[BP_ZMODE] >> 4) & 1);
	prm[CP_ZFN] = (bp[BP_ZMODE] >> 1) & 7;
	prm[CP_ZV] = f2 ? gx_zcomp((bp[BP_PE_CTRL] >> 3) & 7, bp[BP_CLEAR_Z]) : bp[BP_CLEAR_Z] & 0xFFFFFF;
	prm[CP_F2] = f2;
	//rgb565_z16 : line pairs from y & ~1
	u32 nl = f2 ? (prm[CP_Y1] - (prm[CP_Y0] & ~1u)) / 2 + 1 : prm[CP_Y1] - prm[CP_Y0] + 1;
	wg_run(p_clear, prm, CP_PRM, (prm[CP_X1] - prm[CP_X0] + 16) / 16, (nl + 15) / 16, 1);
	wg_fb_dirty();
}

void wg_copy(const gx_snap* st)
{
	const u32* bp = st->bp;
	u32 ctrl = bp[BP_COPY];
	u32 prm[CP_PRM];
	memset(prm, 0, sizeof(prm));
	prm[CP_FMT] = bp[BP_PE_CTRL] & 7;
	prm[CP_Z] = prm[CP_FMT] == SW_PF_Z24;
	prm[CP_X0] = bp[BP_COPY_SRC] & 0x3FF;
	prm[CP_Y0] = (bp[BP_COPY_SRC] >> 10) & 0x3FF;
	prm[CP_X1] = prm[CP_X0] + (bp[BP_COPY_SIZE] & 0x3FF);
	prm[CP_Y1] = prm[CP_Y0] + ((bp[BP_COPY_SIZE] >> 10) & 0x3FF);
	u32 f0 = bp[BP_COPY_FILTER0], f1 = bp[BP_COPY_FILTER1];
	prm[CP_WP] = (f0 & 63) + ((f0 >> 6) & 63);
	prm[CP_WC] = ((f0 >> 12) & 63) + ((f0 >> 18) & 63) + (f1 & 63);
	prm[CP_WN] = ((f1 >> 6) & 63) + ((f1 >> 12) & 63);
	for (u32 i = 0; i < 7; i++)
		prm[CP_F + i] = (i < 4 ? f0 >> (6 * i) : f1 >> (6 * (i - 4))) & 63;
	prm[CP_CT] = ctrl & 1;
	prm[CP_CB] = (ctrl >> 1) & 1;
	u32 g = (ctrl >> 7) & 3;
	prm[CP_GAM] = g == 3 ? 2 : g;
	o_n = 0;
	//odd x : read from x & ~1 , grid column min(w , 16) - 1 not stored (the clear keeps the rect)
	u32 x0 = prm[CP_X0], x1 = prm[CP_X1], w = x1 - x0 + 1;
	prm[CP_X0] = x0 & ~1u;
	prm[CP_X1] = prm[CP_X0] + w - 1;
	prm[CP_OX] = x0 & 1 ? (w < 16 ? w - 1 : 15) : ~0u;
	if ((ctrl >> 14) & 1)
		copy_xfb(st, ctrl, prm);
	else
		copy_tex(st, ctrl, prm);
	prm[CP_X0] = x0;
	prm[CP_X1] = x1;
	if ((ctrl >> 11) & 1)
		copy_clear(st, prm);
}
