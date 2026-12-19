//software renderer backend : state tracking , draws (sw_raster.cpp -> sw_pe.cpp) , bp ops (efb copies
//sw_copy.cpp , tmem ops -> tex) , efb peek/poke
//
//peek/poke (cpu thread , after gx_sync) : color as a r g b 8 bit words , converted from/to the BP_PE_CTRL
//format (6/5 bit channels widened by bit replication , narrowed by truncation) ; the alpha a peek returns
//comes from PE_CFG alpha read (pe 0x08 bits 0-1) : 0 reads 0x00 , 1 reads 0xFF , 2/3 the pixel's alpha
//(255 in formats w/o one) . z : the 24 bit z word . pokes write the pixel as is (no z test , blend or masks)
//rgb565_z16 (gx_efb.h) : a peek hangs a wii (measured twice) ; here pixel (x , y < 264) , sample 0 (*) , a poke writes all 3
#include "sw_int.h"
#include "gc/gx/gx_cp.h"
#include "gc/gc_context.h"
#include "gc/gc_config.h"
#include "sw_trace.h"
#include "sw_gold.h"

u32* sw_efb;
tex_ctx* sw_tex;
tev_ctx* sw_tev;
static u32 sw_seq;
static bool sw_seq_ok;

#define SW_EFB_WORDS (SW_EFB_PIX * 2)

static bool sw_init()
{
	sw_efb = (u32*)calloc(SW_EFB_WORDS, 4);
	if (!sw_efb || !tex_init())
		return false;
	sw_tex = tex_create();
	sw_tev = tev_create();
	if (!sw_tex || !sw_tev)
		return false;
	sw_generic = gc_cfg.gx_sw_generic;
	if (gc_cfg.gx_trace)
		sw_trc_open(gc_cfg.gx_trace, gc_cfg.gx_trace_skip, gc_cfg.gx_trace_count);
	if (gc_cfg.gx_golden)
		sw_gold_open(gc_cfg.gx_golden, gc_cfg.gx_golden_skip, gc_cfg.gx_golden_count);
	//the trace / golden vectors / profile record the serial path's order (tiles , quads , texture reads)
	if (gc_cfg.gx_sw_threads > 1 && !gc_cfg.gx_trace && !gc_cfg.gx_golden && !gc_cfg.gx_profile && !sw_par_init(gc_cfg.gx_sw_threads))
		printf("gx: no sw raster threads , drawing serially\n");
	return true;
}

static void sw_reset()
{
	sw_wait();
	memset(sw_efb, 0, SW_EFB_WORDS * 4);
	sw_bb[0] = sw_bb[2] = 0x3FE;
	sw_bb[1] = sw_bb[3] = 0;
	sw_bb_acc.clear();
	tex_reset();
	tex_release();
	sw_seq_ok = false;
	sw_trc_reset();
	if (sw_gold)
		sw_gold_reset();
}

static void sw_term()
{
	sw_par_term();
	sw_trc_close();
	sw_gold_close();
	if (sw_tev)
		tev_destroy(sw_tev);
	if (sw_tex)
		tex_destroy(sw_tex);
	tex_term();
	sw_raster_term();
	free(sw_efb);
	sw_efb = 0;
	sw_tex = 0;
	sw_tev = 0;
}

static void sw_state(const gx_snap* st)
{
	if (sw_seq_ok && st->seq == sw_seq)
		return;
	tex_setup(sw_tex, st);
	tev_setup(sw_tev, st);
	sw_raster_setup(st);
	sw_pe_setup(st);
	sw_seq = st->seq;
	sw_seq_ok = true;
}

static void sw_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	sw_state(st);
	if (sw_trc)
		sw_trc_draw(st, n);
	if (sw_gold)
		sw_gold_draw(st, t, n);
	u32 k = 0;
	//rgb565_z16 : a pixel's words are in other tiles' (gx_efb.h) , drawn serially after what is queued
	if (sw_par)
	{
		k = sw_ds0.pe.z16 ? 0 : sw_par_draw(st, t, n);
		if (k == n)
			return;
		sw_wait();
	}
	sw_raster(t + k, n - k);
	sw_bb_flush();
}

static void sw_op(const gx_snap* st, u32 reg)
{
	//tmem loads , invalidates change the cache , not what queued draws sample (sw_par.cpp)
	if (reg == BP_COPY)
		sw_wait();
	if (sw_trc || reg == BP_COPY)
		sw_trc_op(st, reg);
	if (sw_gold)
		sw_gold_op(st, reg, false);
	switch (reg)
	{
	case BP_COPY:
		sw_copy(st);
		break;
	case BP_PRELOAD:
		tex_preload(st);
		break;
	case BP_TLUT_LOAD:
		tex_tlut_load(st);
		break;
	case BP_TEX_INVAL:
		tex_invalidate(st);
		break;
	}
	if (sw_gold)
		sw_gold_op(st, reg, true);
}

static void sw_sync()
{
	if (sw_par)
		sw_par_sync();
	if (sw_trc)
		sw_trc_sync();
	if (sw_gold)
		sw_gold_sync();
}

//rgb565_z16 : the word of sample 0 of pixel (x , y) as a 565 / z16 word , set : all 3 samples to v
static u32 sw_f2_px(u32 x, u32 y, bool z, const u32* set)
{
	if (y >= GX_F2_H)
		return 0;
	u32* w = (z ? SW_EFB_Z : sw_efb) + gx_f2_idx(x, y);
	u32 s[3];
	if (set)
	{
		u32 v[3] = { *set & 0xFFFF, *set & 0xFFFF, *set & 0xFFFF };
		gx_f2_set(w, v);
		return 0;
	}
	gx_f2_get(w, s);
	return s[0];
}

static u32 sw_peek(u32 x, u32 y, bool z)
{
	if (x >= SW_EFB_W || y >= SW_EFB_H)
		return 0;
	sw_wait();
	u32 i = y * SW_EFB_W + x;
	bool f2 = sw_fmt(&gx_bp) == SW_PF_RGB565;
	if (f2 && z)
		return sw_f2_px(x, y, true, 0);
	if (z)
	{
		if (sw_trc)
			sw_trc_efb(x, y, true, false, SW_EFB_Z[i]);
		if (sw_gold)
			sw_gold_efb(x, y, true, false, SW_EFB_Z[i], SW_EFB_Z[i]);
		return SW_EFB_Z[i];
	}
	u8 c[4];
	sw_efb_dec(sw_fmt(&gx_bp), f2 ? sw_f2_px(x, y, false, 0) : sw_efb[i], c);
	u32 ar = gc_ctx()->pe.cfg[4] & 3;
	u32 a = ar == 0 ? 0 : ar == 1 ? 255
	                              : c[3];
	u32 v = a << 24 | (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
	if (sw_trc)
		sw_trc_efb(x, y, false, false, v);
	if (sw_gold)
		sw_gold_efb(x, y, false, false, sw_efb[i], v);
	return v;
}

static void sw_poke(u32 x, u32 y, bool z, u32 v)
{
	if (x >= SW_EFB_W || y >= SW_EFB_H)
		return;
	sw_wait();
	u32 i = y * SW_EFB_W + x;
	if (sw_trc)
		sw_trc_efb(x, y, z, true, v);
	if (sw_fmt(&gx_bp) == SW_PF_RGB565)
	{
		u8 c[4] = { (u8)(v >> 16), (u8)(v >> 8), (u8)v, (u8)(v >> 24) };
		u32 e = z ? v : sw_efb_enc(SW_PF_RGB565, c);
		sw_f2_px(x, y, z, &e);
		return;
	}
	if (z)
	{
		if (sw_gold)
			sw_gold_efb(x, y, true, true, v & 0xFFFFFF, v);
		SW_EFB_Z[i] = v & 0xFFFFFF;
		return;
	}
	u8 c[4] = { (u8)(v >> 16), (u8)(v >> 8), (u8)v, (u8)(v >> 24) };
	u32 e = sw_efb_enc(sw_fmt(&gx_bp), c);
	if (sw_gold)
		sw_gold_efb(x, y, false, true, e, v);
	sw_efb[i] = e;
}

//the queued draws widen the box first
static void sw_bbox_set(u32 i, u32 lo, u32 hi)
{
	sw_wait();
	sw_bb[i * 2] = lo;
	sw_bb[i * 2 + 1] = hi;
}

static void sw_bbox_get(u16 v[4])
{
	sw_wait();
	gx_bbox_out(sw_bb, v);
}

gx_backend gx_be_sw = {
	"sw",
	sw_init,
	sw_reset,
	sw_term,
	sw_draw,
	sw_op,
	sw_sync,
	sw_peek,
	sw_poke,
	sw_bbox_set,
	sw_bbox_get,
};
