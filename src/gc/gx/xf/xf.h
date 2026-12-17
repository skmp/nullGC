#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"

//transform unit + primitive assembly (module xf/ , gx thread)
//gx_vtx -> position/normal transform (matrix indices) , projection , lighting (2 channels) , texgen ,
//post transform -> primitive assembly (GX_PRIM_*) -> clip (view volume , near/far) -> cull -> viewport ->
//gx_tri in su space (gx_types.h : 1/12 px , +342 bias , window z , w , colors 0-255 , s t q) through gx_tri_new()
//lines/points become 2 triangles each (BP_LINE_PT width/size/tex offsets) , flags GX_TRI_LINE/POINT
//
//reads : gx_xf (gx_cp.h) : matrices , normal/post matrices , lights , all XF_* regs (gx_regs.h)
//        gx_bp.bp[BP_GENMODE] (cull mode , texgen/color counts) , gx_bp.bp[BP_LINE_PT]
//        gx_cpr.vcd (what the vertices carry , if needed beyond XF_INVTXSPEC)
//produces : gx_tri (gx_tri_new() slots , filled completely before the next gx_tri_new)
//precision : ieee single , document the clip/guard band and su rounding choices in the module

bool xf_init();
void xf_reset();
void xf_term();

//xf memory / regs [addr , addr+n) were written (gx_xf has the values) , for cached derived state
void xf_changed(u32 addr, u32 n);
//one draw : prim GX_PRIM_* , v[0..n)
void xf_draw(u32 prim, const gx_vtx* v, u32 n);
