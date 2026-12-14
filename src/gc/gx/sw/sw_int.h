#pragma once
#include "sw.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tev/tev.h"

//sw renderer internals (raster sw_raster.cpp , pe sw_pe.cpp , efb copies sw_copy.cpp , glue sw.cpp)

#define SW_EFB_PIX (SW_EFB_W * SW_EFB_H)
#define SW_TILE 32
#define SW_TILES_X ((SW_EFB_W + SW_TILE - 1) / SW_TILE)
#define SW_TILES_Y ((SW_EFB_H + SW_TILE - 1) / SW_TILE)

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
	bool z16;//rgb565_z16 : 16 bit z
	bool zen, zupd, early;
	u32 zfunc;
	bool blend, logic, sub, dither;
	u32 sf, df, lop;
	u32 wmask;//efb color bits a pixel write may change (color/alpha update , format)
	bool dsta;
	u8 dsta_v;
	u32 lines;//field mask , bit 0 odd lines , bit 1 even
	u32 fog;//0 off , else the fog type (2 linear , 4 exp , 5 exp2 , 6 backexp , 7 backexp2)
	bool fog_ortho, fog_range;
	f32 fog_a, fog_c;
	s32 fog_bmag;
	u32 fog_bsh;
	s32 fog_center;//su pixels
	u32 fog_k[10];
	s32 fog_clr[3];
};
extern sw_pe_t sw_pe;
//su pixel -> efb pixel : efb = su - ofs (scissor offset , sw_raster_setup)
extern s32 sw_ofs_x, sw_ofs_y;

void sw_pe_setup(const gx_snap* st);
//one quad of the rasterizer : early z , shading (tev or the test hook) , late z , fog , blend , efb write
void sw_pe_quad(gx_quad* q);

//efb pixel <-> r g b a 8 bit , per format
void sw_efb_dec(u32 fmt, u32 v, u8 c[4]);
u32 sw_efb_enc(u32 fmt, const u8 c[4]);
static INLINE u32 sw_fmt(const gx_snap* st)
{
	return st->bp[BP_PE_CTRL] & 7;
}

void sw_raster_setup(const gx_snap* st);
void sw_raster(const gx_tri* t, u32 n);

//BP_COPY : efb -> xfb / texture , clear
void sw_copy(const gx_snap* st);

//deterministic 2^x (x <= 0) , + - * only , same bits everywhere
f64 sw_exp2(f64 x);
