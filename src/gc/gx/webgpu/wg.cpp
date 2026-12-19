//webgpu backend : draw batching (setup/ records , state slots , tile lists) , flush/dispatch , ops , sync ,
//the fb shadow for peek/poke , gx_be_webgpu . wg.h has the model
//costs : a flush per op/sync/peek (not waited for) ; a peek after gpu work reads the whole fb back once
//(2.7mb) , later peeks hit the shadow until the next draw/op ; copies read their output back synchronously
//(copy module) . later : batched/deferred copy readback , dirty tile tracking for the shadow
#include "wg.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/gx_bbox.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gc_context.h"
#include "gc/mem/gmem.h"
#include "platform/plat.h"

static plat_mutex* mtx;
static gx_prim* prims;
static u32 nprim;
static u32* sts;
static u32 nst, st_seq;
static gx_rs rs;
static u32 rs_seq;
static bool rs_ok;
static gx_bins bins;
static u32* tl;
static u32 tl_est;
static u32* fbs;
static bool fb_stale;
//the batch draws rgb565_z16 (gx_efb.h , raster_main's tiles[1] bit 0) , a batch is all of one kind
static bool b_f2;
static u8* tmp;
static WGPUComputePipeline p_raster, p_bbox;

//wgsl/common.wgsl OUT_BB , BB_TILES
static_assert(WG_OUT_BB / 4 == 2097664 && GX_TILES == 340, "wgsl bbox layout");

static void wg_term();

static bool wg_init()
{
	mtx = plat_mutex_create();
	prims = (gx_prim*)malloc(sizeof(gx_prim) * WG_MAX_PRIMS);
	sts = (u32*)malloc(WG_MAX_ST * WG_ST_WORDS * 4);
	tl = (u32*)malloc(WG_TL_WORDS * 4);
	fbs = (u32*)calloc(WG_FB_WORDS, 4);
	tmp = (u8*)malloc(WG_OUT_BYTES);
	gx_bins_init(&bins);
	if (!mtx || !prims || !sts || !tl || !fbs || !tmp || !wg_dev_init())
		return false;
	p_raster = wg_pipeline("raster_main");
	p_bbox = wg_pipeline("pe_bbox");
	if (!p_raster || !p_bbox || !wg_tex_init() || !wg_copy_init())
		return false;
	return true;
}

static void wg_reset()
{
	plat_mutex_lock(mtx);
	nprim = nst = tl_est = 0;
	rs_ok = false;
	memset(fbs, 0, WG_FB_BYTES);
	WGPUCommandEncoder ce = wgpuDeviceCreateCommandEncoder(wg_dev, 0);
	wgpuCommandEncoderClearBuffer(ce, wg_buf[WG_B_FB], 0, WG_FB_BYTES);
	WGPUCommandBuffer cb = wgpuCommandEncoderFinish(ce, 0);
	wgpuQueueSubmit(wg_q, 1, &cb);
	wgpuCommandBufferRelease(cb);
	wgpuCommandEncoderRelease(ce);
	fb_stale = false;
	u32 bb[WG_OUT_BB_WORDS];
	for (u32 i = 0; i < WG_OUT_BB_WORDS; i++)
		bb[i] = i & 1 ? 0 : 0xFFFFFFFF;
	bb[0] = bb[2] = 0x3FE;
	wg_write(WG_B_OUT, WG_OUT_BB, bb, sizeof(bb));
	wg_tex_reset();
	wg_wait_idle();
	plat_mutex_unlock(mtx);
}

static void wg_term()
{
	if (wg_dev)
	{
		wg_copy_term();
		wg_tex_term();
	}
	wg_dev_term();
	gx_bins_free(&bins);
	free(prims);
	free(sts);
	free(tl);
	free(fbs);
	free(tmp);
	prims = 0;
	sts = 0;
	tl = 0;
	fbs = 0;
	tmp = 0;
	if (mtx)
		plat_mutex_destroy(mtx);
	mtx = 0;
}

void wg_flush()
{
	if (!nprim)
		return;
	if (gx_bin(&bins, prims, nprim) && bins.n <= WG_TL_MAX)
	{
		u32 n = 0;
		for (u32 b = bins.lo; b <= bins.hi; b++)
			if (bins.count[b])
			{
				u32* e = tl + 4 + n * 4;
				e[0] = b;
				e[1] = bins.start[b];
				e[2] = bins.count[b];
				e[3] = 0;
				n++;
			}
		tl[0] = n;
		tl[1] = b_f2;
		tl[2] = tl[3] = 0;
		wg_write(WG_B_PRIM, 0, prims, nprim * (u32)sizeof(gx_prim));
		wg_write(WG_B_ST, 0, sts, nst * WG_ST_WORDS * 4);
		wg_write(WG_B_TILE, 0, tl, (4 + n * 4) * 4);
		wg_write(WG_B_TILE, WG_TL_IDX * 4, bins.idx, bins.n * 4);
		if (n)
			wg_run(p_raster, 0, 0, n, 1, 1);
		fb_stale = true;
	}
	else
		printf("gx: webgpu: binning failed , %u triangles dropped\n", nprim);
	nprim = nst = tl_est = 0;
}

//the slot for st , created (+ the module aux words) when st changed
static u32 state_slot(const gx_snap* st)
{
	if (nst && st_seq == st->seq)
		return nst - 1;
	u32 aux[WG_ST_WORDS];
	memset(aux, 0, sizeof(aux));
	//the hooks may flush (tc space)
	wg_pe_state(st, aux + WG_SA_PE);
	wg_tev_state(st, aux + WG_SA_TEV);
	wg_tex_state(st, aux + WG_SA_TEX);
	if (nst == WG_MAX_ST)
		wg_flush();
	u32* s = sts + nst * WG_ST_WORDS;
	memcpy(s, aux, sizeof(aux));
	memcpy(s + WG_SW_BP, st->bp, sizeof(st->bp));
	memcpy(s + WG_SW_TEVREG, st->tevreg, sizeof(st->tevreg));
	s[WG_SW_SEQ] = st->seq;
	s[WG_SW_OFSX] = (u32)rs.ofs_x;
	s[WG_SW_OFSY] = (u32)rs.ofs_y;
	st_seq = st->seq;
	return nst++;
}

static void wg_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	plat_mutex_lock(mtx);
	if (!rs_ok || rs_seq != st->seq)
	{
		gx_rs_setup(&rs, st);
		rs_seq = st->seq;
		rs_ok = true;
	}
	bool f2 = (st->bp[BP_PE_CTRL] & 7) == SW_PF_RGB565;
	if (f2 != b_f2)
	{
		wg_flush();
		b_f2 = f2;
	}
	if (!gx_rs_empty(&rs))
		for (u32 i = 0; i < n; i++)
		{
			gx_prim p;
			if (!gx_prim_setup(&rs, &t[i], &p))
				continue;
			u32 c = (u32)((p.x1 / GX_TILE - p.x0 / GX_TILE + 1) * (p.y1 / GX_TILE - p.y0 / GX_TILE + 1));
			if (nprim == WG_MAX_PRIMS || tl_est + c > WG_TL_MAX)
				wg_flush();
			p.st = state_slot(st);
			prims[nprim++] = p;
			tl_est += c;
		}
	plat_mutex_unlock(mtx);
}

static void wg_op(const gx_snap* st, u32 reg)
{
	plat_mutex_lock(mtx);
	wg_flush();
	switch (reg)
	{
	case BP_COPY:
		wg_copy(st);
		break;
	case BP_PRELOAD:
	case BP_TLUT_LOAD:
	case BP_TEX_INVAL:
		wg_tex_op(st, reg);
		break;
	}
	plat_mutex_unlock(mtx);
}

static void wg_sync()
{
	plat_mutex_lock(mtx);
	wg_flush();
	plat_mutex_unlock(mtx);
}

const u32* wg_fb_get()
{
	wg_flush();
	if (fb_stale)
	{
		wg_read(WG_B_FB, 0, fbs, WG_FB_BYTES);
		fb_stale = false;
	}
	return fbs;
}

void wg_fb_put(u32 i, u32 n)
{
	wg_write(WG_B_FB, (u64)i * 4, fbs + i, n * 4);
}

void wg_fb_dirty()
{
	fb_stale = true;
}

void wg_out_to_ram(u32 ofs, u32 pa, u32 n)
{
	if (n > WG_OUT_BYTES)
		n = WG_OUT_BYTES;
	wg_read(WG_B_OUT, ofs, tmp, n);
	g_copy_in(pa, tmp, n);
}

//the fb (color + z words) , for the compare backend
void wg_fb_copy(u32* dst)
{
	plat_mutex_lock(mtx);
	memcpy(dst, wg_fb_get(), WG_FB_BYTES);
	plat_mutex_unlock(mtx);
}

static u32 wg_peek(u32 x, u32 y, bool z)
{
	if (x >= GX_EFB_W || y >= GX_EFB_H)
		return 0;
	plat_mutex_lock(mtx);
	u32 i = y * GX_EFB_W + x;
	//rgb565_z16 : sample 0 (sw.cpp , a wii hangs)
	bool f2 = sw_fmt(&gx_bp) == SW_PF_RGB565;
	if (f2)
		i = y < GX_F2_H ? gx_f2_idx(x, y) : 0;
	const u32* fb = wg_fb_get() + (z ? GX_EFB_W * GX_EFB_H : 0);
	u32 v = f2 ? (y < GX_F2_H ? fb[i] & 0xFFFF : 0) : fb[i];
	plat_mutex_unlock(mtx);
	if (z)
		return v;
	u8 c[4];
	sw_efb_dec(sw_fmt(&gx_bp), v, c);
	u32 ar = gc_ctx()->pe.cfg[4] & 3;
	u32 a = ar == 0 ? 0 : ar == 1 ? 255
	                              : c[3];
	return a << 24 | (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
}

static void wg_poke(u32 x, u32 y, bool z, u32 v)
{
	if (x >= GX_EFB_W || y >= GX_EFB_H)
		return;
	u32 i = y * GX_EFB_W + x;
	if (z)
	{
		i += GX_EFB_W * GX_EFB_H;
		v &= 0xFFFFFF;
	}
	else
	{
		u8 c[4] = { (u8)(v >> 16), (u8)(v >> 8), (u8)v, (u8)(v >> 24) };
		v = sw_efb_enc(sw_fmt(&gx_bp), c);
	}
	plat_mutex_lock(mtx);
	wg_flush();
	if (sw_fmt(&gx_bp) == SW_PF_RGB565)
	{
		//all 3 samples
		if (y < GX_F2_H)
		{
			wg_fb_get();
			u32 j = gx_f2_idx(x, y) + (z ? GX_EFB_W * GX_EFB_H : 0), sv[3] = { v & 0xFFFF, v & 0xFFFF, v & 0xFFFF };
			gx_f2_set(fbs + j, sv);
			wg_fb_put(j, 2);
		}
		plat_mutex_unlock(mtx);
		return;
	}
	fbs[i] = v;
	wg_fb_put(i, 1);
	plat_mutex_unlock(mtx);
}

//the box after the draws before : the tiles' slots folded in (wgsl/pe.wgsl pe_bbox)
static void wg_bbox_set(u32 i, u32 lo, u32 hi)
{
	plat_mutex_lock(mtx);
	wg_flush();
	u32 prm[3] = { 1 + i, lo, hi };
	wg_run(p_bbox, prm, 3, 1, 1, 1);
	plat_mutex_unlock(mtx);
}

static void wg_bbox_get(u16 v[4])
{
	plat_mutex_lock(mtx);
	wg_flush();
	u32 prm[1] = { 0 }, bb[4];
	wg_run(p_bbox, prm, 1, 1, 1, 1);
	wg_read(WG_B_OUT, WG_OUT_BB, bb, sizeof(bb));
	plat_mutex_unlock(mtx);
	gx_bbox_out(bb, v);
}

gx_backend gx_be_webgpu = {
	"webgpu",
	wg_init,
	wg_reset,
	wg_term,
	wg_draw,
	wg_op,
	wg_sync,
	wg_peek,
	wg_poke,
	wg_bbox_set,
	wg_bbox_get,
};
