#pragma once
#include "types.h"
#include "gc/gx/backend.h"

//software reference renderer (module sw/ , backend gx_be_sw , gx thread) , the golden model for the
//webgpu and fpga renderers : 32x32 tile binning , rasterization (top left fill rule , 1/12 px su) ,
//scissor (+ offset) , linear z and colors , perspective correct texcoords -> gx_quad -> tev (tev/) -> fog , alpha/z/blend/logic ,
//dither , efb formats -> efb ; efb copies (xfb : y scale , gamma , rgb -> yuyv ; texture : all formats ,
//box downscale , clear) ; cpu peek/poke . deterministic : integer math per pixel (setup/) , same bits on
//every host , threaded or inline
//
//reads : the snapshot bp (scissor , su/tc scale , pe regs , fog , copy regs , ...) , PE_CFG regs (peek/poke)
//consumes : gx_tri ; uses tev_* and tex_* (tex owns tmem , the sw backend calls its bp ops)
//
//efb : one linear buffer (the unified storage buffer model) , SW_EFB_W x SW_EFB_H color words then as many
//z words , row major . a color word holds the pixel's 24 efb bits as the format in BP_PE_CTRL has them
//(the hw efb is 24 bits/pixel , a format change reinterprets the bits , no conversion) :
//  rgb8_z24 : r << 16 | g << 8 | b        rgba6_z24 : r << 18 | g << 12 | b << 6 | a (6 bits each)
//  rgb565_z16 : r << 11 | g << 5 | b (one sample , the multisample layout is not modelled)
//z words : 24 bit z , rgb565_z16 keeps the top 16 bits (the low 8 are 0 , linear , the compressed z
//formats of BP_PE_CTRL bits 3-5 are treated as linear)
#define SW_EFB_W 640
#define SW_EFB_H 528

extern u32* sw_efb;
#define SW_EFB_Z (sw_efb + SW_EFB_W * SW_EFB_H)

//tests : replaces tev_shade (in , out) when set , so the raster/pe can be checked w/o the tev module
typedef void sw_shade_fn(const gx_quad* in, gx_quad_out* out);
extern sw_shade_fn* sw_shade_hook;

//the deferred draws (--gx-sw-threads) are in the efb when this returns : whoever reads sw_efb outside the backend
//calls (tests , the sw+webgpu compare) . no-op on the serial path
void sw_wait();

//rgb -> y u v , what efb copies use (xfb , intensity formats) , bt.601 studio range , 8 bit fixed point
void sw_rgb_yuv(const u8 c[4], u8 yuv[3]);
