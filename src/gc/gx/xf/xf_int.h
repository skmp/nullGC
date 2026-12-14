#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"

//xf module internals , shared by xf.cpp (transform , lighting , texgen) and xf_prim.cpp (primitive assembly ,
//clipping , culling , setup)

//transformed vertex : clip space position + lit colors + texcoords , one flat float array so the clipper
//interpolates everything the same way (attributes are linear in clip space)
#define XV_P 0//x y z w
#define XV_C 4//[chan][r g b a] , 0-255
#define XV_T 12//[coord][s t q]
#define XV_N 36
struct xf_vert
{
	f32 a[XV_N];
};

//per draw state , decoded from the xf/bp regs at the start of a draw
struct xf_state
{
	u32 ncol, ntex;
	f32 vp[6];//viewport scale x y z , offset x y z
	u32 cull;//BP_GENMODE cull , 0 none 1 back 2 front 3 all
	u32 line_pt;//BP_LINE_PT
	u32 tc_ofs;//texcoords w/ line offsets (bit i) , point offsets (bit 8 + i) enabled
};
extern xf_state xf_st;

//guard band , window coordinates (su units w/o the fraction , the +342 bias included) a primitive is clipped to
//keeps every su coordinate in [0 , 2048 << GX_SU_FRAC] , i.e. 15 bits + sign for the rasterizer's edge math
#define XF_GB_MIN 0.0f
#define XF_GB_MAX 2047.0f
//w below this is behind the eye (clipped away , perspective divide stays finite)
#define XF_W_MIN 1.0e-7f

//primitive assembly + clip + cull + setup of the transformed vertices of one draw (xf_prim.cpp)
void xf_assemble(u32 prim, const xf_vert* v, u32 n);
//clip space -> su space vertex (xf_prim.cpp)
void xf_setup_vtx(const xf_vert* v, gx_svtx* o);
