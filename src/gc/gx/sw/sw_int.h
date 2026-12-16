#pragma once
#include "sw.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tev/tev.h"
#include "gc/gx/setup/setup.h"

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
	bool z16;//rgb565_z16 : 16 bit z
	bool zen, zupd, early;
	u32 zfunc;
	bool blend, logic, sub, dither;
	u32 sf, df, lop;
	u32 wmask;//efb color bits a pixel write may change (color/alpha update , format)
	bool dsta;
	u8 dsta_v;
	u32 lines;//field mask , bit 0 odd lines , bit 1 even
	gx_fog fog;//setup/ , fog.type 0 : off
};
extern sw_pe_t sw_pe;
//su pixel -> efb pixel : efb = su - ofs (scissor offset , sw_raster_setup)
extern s32 sw_ofs_x, sw_ofs_y;

void sw_pe_setup(const gx_snap* st);
//one quad of the rasterizer : early z , shading (tev or the test hook) , late z , fog , blend , efb write
void sw_pe_quad(gx_quad* q);
//the same , for the trace : m = the pixels left after the field mask , early z , the tev (alpha test) , the
//pixels written (after late z)
void sw_pe_quad_t(gx_quad* q, u32 m[4]);

//efb pixel <-> r g b a 8 bit , per format
void sw_efb_dec(u32 fmt, u32 v, u8 c[4]);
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

//BP_COPY : efb -> xfb / texture , clear
void sw_copy(const gx_snap* st);
