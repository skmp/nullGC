#pragma once
#include "types.h"

//tex module internals (tex.cpp , tex_dec.cpp)

//tmem : 1mb , one array of words , word i holds tmem bytes 4i..4i+3 as a be value (the u32 a g_r32 gives) ,
//so ram -> tmem loads and the decoders never swap bytes . byte addresses wrap at 1mb
//0x00000-0x7FFFF is the "even" half , 0x80000-0xFFFFF the "odd" half (tluts live there too)
#define TEX_TMEM_SIZE 0x100000
#define TEX_TMEM_MASK (TEX_TMEM_SIZE - 1)
#define TEX_TLUT_BASE 0x80000
extern u32 tex_tmem[TEX_TMEM_SIZE / 4];

//texture formats (BP_TX_IMAGE0 bits 20-23)
#define TF_I4 0x0
#define TF_I8 0x1
#define TF_IA4 0x2
#define TF_IA8 0x3
#define TF_RGB565 0x4
#define TF_RGB5A3 0x5
#define TF_RGBA8 0x6
#define TF_CI4 0x8
#define TF_CI8 0x9
#define TF_CI14X2 0xA
#define TF_CMPR 0xE
//tlut formats (BP_TX_TLUT bits 10-11)
#define TL_IA8 0
#define TL_RGB565 1
#define TL_RGB5A3 2

//block geometry : log2 width/height in texels , 32 byte blocks (rgba8 : 64 , ar then gb)
bool tex_fmt_ok(u32 fmt);
bool tex_fmt_ci(u32 fmt);
u32 tex_blk_wl(u32 fmt);
u32 tex_blk_hl(u32 fmt);
//bytes of a w x h level (whole blocks)
u32 tex_level_bytes(u32 fmt, u32 w, u32 h);

//texture cache budget , the same rule in every renderer's cache (tex.cpp , webgpu/wg_tex.cpp) : an image
//(levels 0 .. nlev - 1 of a w x h map) costs tex_img_cost , a miss w/ more than TEX_BUDGET cached drops
//the whole cache first . the cost is the larger of the decoded (4 bytes a texel) and raw sizes per level ,
//so the raw bytes of the cached images never pass TEX_BUDGET + TEX_COST_MAX
#define TEX_BUDGET (96 << 20)
#define TEX_COST_MAX (6 << 20)//1024 x 1024 , 11 levels
u32 tex_img_cost(u32 fmt, u32 w, u32 h, u32 nlev);

//where the blocks of a level come from
struct tex_src
{
	bool tmem;//false : ram at a ; true : tmem , a = even , b = odd (rgba8 gb blocks)
	u32 a, b;
};

//decodes one w x h level -> out (w*h r g b a bytes , row major) , ci : palette at tmem byte address tlut
void tex_dec_level(u32 fmt, const tex_src* s, u32 w, u32 h, u32 tlut_fmt, u32 tlut, u8* out);
