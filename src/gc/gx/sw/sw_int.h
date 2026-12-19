#pragma once
#include "sw.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tev/tev.h"
#include "gc/gx/setup/setup.h"
#include "gc/gx/setup/fog.h"
#include "gc/gx/gx_bbox.h"
#include "gc/gx/gx_efb.h"

//sw renderer internals (raster sw_raster.cpp , pe sw_pe.cpp , efb copies sw_copy.cpp , glue sw.cpp)

#define SW_EFB_PIX (SW_EFB_W * SW_EFB_H)

//efb pixel formats , BP_PE_CTRL bits 0-2
#define SW_PF_RGB8 0
#define SW_PF_RGBA6 1
#define SW_PF_RGB565 2
#define SW_PF_Z24 3//color reads as rgb8 , efb copies read the z buffer

//the tev/tex contexts (sw.cpp)
extern tev_ctx* sw_tev;
extern tex_ctx* sw_tex;

//decoded pe state (sw_pe_setup from the snapshot)
struct sw_pe_t
{
	u32 fmt;//SW_PF_*
	bool z16;//rgb565_z16 : 3 samples a pixel , 16 bit z (gx_efb.h)
	bool aa;//z16 + BP_GENMODE bit 9 : multisampling , a coverage per sample (sw_raster.cpp)
	u32 zf;//BP_PE_CTRL bits 3-5 , the z16 compression (gx_zcomp)
	s8 aa_pos[4][3][2];//sample k of a pixel w/ odd x (bit 0) , odd y (bit 1) : x y in 1/12 px from its top left
	bool zen, zupd, early;
	u32 zfunc;
	bool blend, logic, dither;
	u32 sf, df, lop;
	u32 wmask;//efb color bits a pixel write may change (color/alpha update , format)
	bool dsta;
	u8 dsta_v;
	u32 lines;//field mask , bit 0 even lines , bit 1 odd
	//bounding box : bb_cov (BP_PE_CTRL bit 6) counts covered pixels , else the ones passing the alpha and z tests ;
	//the lines whose covered pixels reach the tev : the field lines , all w/o bb_cov (the alpha test is needed)
	bool bb_cov;
	u32 tlines;
	gx_fog fog;//setup/fog.h , fog.type 0 : off
	bool plain;//no fog , blend , logic op , dither : a pixel is its tev color (+ dst alpha) encoded
};
//the pixels of a quad on written lines (quads start on even lines : pixels 0 1 even , 2 3 odd)
#define SW_FIELD_PX(l) (((l) & 1 ? 3u : 0u) | ((l) & 2 ? 12u : 0u))

//pe bounding box (gx_bbox.h) : the box , the pixels this thread counted go in at sw_bb_flush (the end of a serial
//draw , of a tile in the deferred queue , sw_par.cpp)
extern u32 sw_bb[4];
extern thread_local gx_bb_acc sw_bb_acc;
void sw_bb_flush();
//the counted pixels of a quad
static INLINE void sw_bb_quad(const gx_quad* q)
{
	sw_bb_acc.add(q->x, q->x, q->y, q->y);
}

//fast paths (sw_raster.cpp , the same bits as the generic quads) , on per draw (sw_ds fast) : not
//--gx-sw-generic , no trace , no test shader
extern bool sw_generic;

//a draw's state : what rasterizing and shading its prims reads . sw_ds0 is the live one (sw_pe_setup ,
//sw_raster_setup , sw_fp_setup from the snapshot , tev/tex sw_tev/sw_tex) , the serial path draws w/ it ; the
//deferred queue (sw_par.cpp) keeps a copy per state change , w/ its own tev/tex contexts
struct sw_ds
{
	sw_pe_t pe;
	s32 ofs_x, ofs_y;//su pixel -> efb pixel : efb = su - ofs (scissor offset)
	const tev_ctx* tev;
	const tex_ctx* tex;
	//fast paths (sw_fp_setup)
	bool fast;
	tev_deps dep;
	bool flat, zq, zc, span;
};
extern sw_ds sw_ds0;

void sw_pe_setup(const gx_snap* st);
//one quad of the rasterizer : early z , shading (tev or the test hook) , late z , fog , blend , efb write (sw_ds0)
void sw_pe_quad(gx_quad* q);
void sw_pe_quad_s(const sw_ds* s, gx_quad* q);
//the same , for the trace : m = the pixels left after the field mask , early z , the tev (alpha test) , the
//pixels written (after late z)
void sw_pe_quad_t(gx_quad* q, u32 m[4]);

//a prim whose tev output is the same at every pixel (constant ras colors , tev_flat) : the tev runs once on a
//quad of those colors , its result stands for every quad's . the calls it stands for still reach the texture
//cache : each quad that would have run the tev tev_touch-es its maps , but only the first 2 of a prim on a
//tile (sw_cst_tev) , the rest change nothing : after 2 passes over the same maps in the same order every map
//hits (a pass drops the cache at most once , a miss over budget , and what it decodes then fits , so the next
//pass decodes the dropped maps again w/o dropping) and a hit changes nothing
struct sw_cst
{
	s32 clr[2][4];//the ras colors (0-255)
	bool ok;//c , pass , z set (the first quad that reached the tev)
	u32 n;//tev runs stood for on this tile
	u8 c[4];
	bool pass;//alpha test
	bool zrep;//z texture replace : z for late z / fog
	u32 z, zf;//zf : for the fog
	u32 v;//c encoded (BP_PE_CTRL format , dst alpha) , for plain pixels
};
//one more quad reached the tev
void sw_cst_tev(const sw_ds* s, sw_cst* k);
//sw_pe_quad w/ the tev's result from k
void sw_pe_quad_c(const sw_ds* s, gx_quad* q, sw_cst* k);
//pixels xl..xr of efb line y (covered , on a tlines line) in one prim of k , z the rasterized z , zf the
//fog's , k->ok . wr : a field line (else only the bounding box)
void sw_pe_span_c(const sw_ds* s, s32 y, s32 xl, s32 xr, u32 z, u32 zf, const sw_cst* k, bool wr);

//a prim's fast path (sw_fp_prim)
#define FP_QUAD 0//quads w/ the attributes they need
#define FP_CST 1//quads , constant shading
#define FP_SPAN 2//spans , constant shading
struct sw_fp
{
	u32 kind;
	u32 col;//color components computed per pixel , bit c * 4 + j
	u32 cst;//constant ones , cv
	s32 cv[2][4];
	u32 tc;//texcoords computed
	bool z, zc;//z computed , the same at every vertex (zv)
	bool zf;//the fog's z computed
	u32 zv;
	sw_cst k;
};

//efb pixel <-> r g b a 8 bit , per format
void sw_efb_dec(u32 fmt, u32 v, u8 c[4]);
//the same inline (loops w/ a constant fmt)
static INLINE void sw_efb_dec_i(u32 fmt, u32 v, u8 c[4])
{
	switch (fmt)
	{
	case SW_PF_RGBA6: {
		u32 r = (v >> 18) & 63, g = (v >> 12) & 63, b = (v >> 6) & 63, a = v & 63;
		c[0] = (u8)(r << 2 | r >> 4);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 2 | b >> 4);
		c[3] = (u8)(a << 2 | a >> 4);
		break;
	}
	case SW_PF_RGB565: {
		u32 r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		c[0] = (u8)(r << 3 | r >> 2);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 3 | b >> 2);
		c[3] = 255;
		break;
	}
	default:
		c[0] = (u8)(v >> 16);
		c[1] = (u8)(v >> 8);
		c[2] = (u8)v;
		c[3] = 255;
		break;
	}
}

u32 sw_efb_enc(u32 fmt, const u8 c[4]);
static INLINE u32 sw_fmt(const gx_snap* st)
{
	return st->bp[BP_PE_CTRL] & 7;
}

void sw_raster_setup(const gx_snap* st);
void sw_raster(const gx_tri* t, u32 n);
void sw_raster_term();
//one set up prim on one 32x32 tile (the golden vector replay , fpga/common/) , what a binned draw does there
void sw_raster_tile(const gx_prim* p, u32 tile);
//sw_ds0's fast path flags from its state (tev , tex , pe)
void sw_fp_setup();
//the deferred queue (sw_par.cpp) : triangle t set up w/ sw_ds0 into p (+ f , sw_ds0.fast) , false : nothing to draw
bool sw_prim(const gx_tri* t, gx_prim* p, sw_fp* f);
//p has a pixel on a field line (lines , sw_pe_t) : 1 , none : 0 , not known : -1
s32 sw_prim_covered(const gx_prim* p, u32 lines);
//prim p (state s , fast path f) on tile [tx0 , tx0 + 31] x [ty0 , ty0 + 31] , k : the prim's sw_cst on this tile
void sw_tile_prim(const sw_ds* s, const gx_prim* p, const sw_fp* f, sw_cst* k, s32 tx0, s32 ty0);

//deferred tile parallel rasterization (sw_par.cpp , --gx-sw-threads n , n > 1) : draws queue their set up
//prims per tile w/ a copy of their state , worker threads run the tiles , each tile's prims in submission order
//(the per pixel order of the serial path) . the queue runs before anything reads or changes what it depends on
//(sw_wait)
bool sw_par_init(u32 n);
void sw_par_term();
extern bool sw_par;
//a draw w/ sw_ds0 (set up for st) , returns the triangles queued , the rest are drawn serially (after sw_wait)
u32 sw_par_draw(const gx_snap* st, const gx_tri* t, u32 n);
//draw done / token : starts the queued work if the workers are idle , doesn't wait
void sw_par_sync();
//tests : prims , state copies per batch (0 : the defaults) , small ones make draws span batches
void sw_par_limits(u32 prims, u32 states);
//everything queued is in the efb when sw_wait (sw.h) returns

//BP_COPY : efb -> xfb / texture , clear
void sw_copy(const gx_snap* st);
//the copy unit's ring (2 x 16 x 16 x 4 bytes) -> get , then <- set , either 0
void sw_copy_ring(u8* get, const u8* set);
#define SW_RING_BYTES 2048

//copy clear , row r of the rect from its y (-1 .. h) : 0 none , 1 all , 2 / 3 only the pixel pairs (x - (x0 & ~1)) >> 1
//even / odd . odd h : 16 row tiles from y , the last one (t rows) as quad rows n = (t + 1) / 2 , the last 2 (bottom
//clamp) or 1 of them (2 rows each , the last below the rect) every other pair . odd y (oy) , even h : not row 0 and
//row h - 1 , n = h / 2 , h <= 16 : rows h - 1 h (h - 3 h - 2 w/ the bottom clamp , -1 0 for h 2) the pairs p w/
//p + n (+ 1) even (measured , docs/hw/GX_PIXEL.md) . odd y w/ an odd h blocks a wii's gp , as even y
static INLINE u32 sw_clear_row(s32 r, u32 h, bool cb, bool oy)
{
	if (oy && !(h & 1))
	{
		s32 e = (s32)h - (h <= 16 ? cb ? 3 : 1 : 1), n = (s32)h >> 1;
		if (r >= 1 && r < e)
			return 1;
		if (h > 16 || r < e || r > e + 1)
			return 0;
		return 2 + ((n + cb) & 1);
	}
	if (r < 0)
		return 0;
	if (!(h & 1))
		return (u32)r < h;
	u32 lt = (h - 1) & ~15u, n = (h - lt + 1) >> 1, k = cb ? 2 : 1, nf = n > k ? n - k : 0;
	if ((u32)r < lt + 2 * nf)
		return 1;
	if ((u32)r >= lt + 2 * n)
		return 0;
	return 2 + ((n + k - 1) & 1);
}
//the rows from y a clear covers whole (all of them unless h is odd ; odd y , even h : none from y)
static INLINE u32 sw_clear_full(u32 h, bool cb, bool oy)
{
	if (!(h & 1))
		return oy ? 0 : h;
	u32 lt = (h - 1) & ~15u, n = (h - lt + 1) >> 1, k = cb ? 2 : 1;
	return lt + (n > k ? 2 * (n - k) : 0);
}
