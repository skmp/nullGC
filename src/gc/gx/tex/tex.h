#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"

//textures (module tex/ , gx thread) : tmem + tlut model , texture formats , sampling , texture cache
//one tmem (global , like the hw) , per renderer contexts (tex_ctx) w/ the decoded map state
//
//reads : snapshot bp : BP_TX_MODE0/1 , BP_TX_IMAGE0-3 , BP_TX_TLUT (per map , BP_TX(reg , map)) ,
//        BP_PRELOAD_* , BP_TLUT_ADDR , BP_TLUT_LOAD , BP_TEX_INVAL ; guest ram (g_r* , gx_ram_ok)
//formats : I4 I8 IA4 IA8 RGB565 RGB5A3 RGBA8 CI4 CI8 CI14X2 (IA8/RGB565/RGB5A3 palettes) CMPR , block tiling
//sampling : wrap clamp/repeat/mirror , nearest/linear , mip modes , lod bias/clamp , lod per 2x2 quad
//cache : decoded data may be cached , invalidated by BP_TEX_INVAL and tex_ram_written (efb copies) only ,
//like the hw (cpu writes to a texture need the game's invalidate)

bool tex_init();
void tex_reset();//tmem cleared , cache dropped
void tex_term();

//bp operations (sw backend op() , stream order)
void tex_preload(const gx_snap* st);//BP_PRELOAD : ram -> tmem
void tex_tlut_load(const gx_snap* st);//BP_TLUT_LOAD : ram -> tmem tlut area
void tex_invalidate(const gx_snap* st);//BP_TEX_INVAL
//guest ram [pa , pa+n) was written by the gx (efb copy to texture)
void tex_ram_written(u32 pa, u32 n);

//decoded map state for one renderer
struct tex_ctx;
tex_ctx* tex_create();
void tex_destroy(tex_ctx* t);
//maps 0-7 from st (call when st->seq changed)
void tex_setup(tex_ctx* t, const gx_snap* st);
//4 pixels of a quad from map , st[i] = s , t in texels w/ GX_TC_FRAC fraction bits (unwrapped) ,
//the lod comes from the 4 coords (all 4 are valid coords even for pixels outside mask) ,
//out[i] = r g b a for the pixels in mask
void tex_sample(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4]);

//sw trace (sw/sw_trace.cpp , off the normal path) : the texels tex_sample reads for the same arguments , as
//source byte addresses (the texel's byte in its block : the 32 byte block is a >> 5 ; rgba8 : the a r byte ,
//its g b byte is 32 on in ram , the same offset from the odd address in tmem ; cmpr : the texel's index byte)
#define TEX_TAP_LIN 1//4 taps a level (s0 t0 , s1 t0 , s0 t1 , s1 t1) , else 1
#define TEX_TAP_TRI 2//levels l0 and l0 + 1
#define TEX_TAP_TMEM 4//tmem byte addresses (preloaded map) , else guest ram
#define TEX_TAP_NONE 8//no texture (bad map) , no taps
struct tex_taps
{
	u32 flags, fmt, l0;
	u32 n;//addresses in a
	u32 a[32];//per pixel in mask : the l0 taps , then the l0 + 1 ones
};
void tex_taps_get(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, tex_taps* out);
//a map's source as the cache keys it (the trace's state records) , false : not a usable map
struct tex_map_src
{
	u32 fmt, w, h, nlev;
	bool tmem;
	u32 a, b;//ram address , or tmem even / odd
	u32 tlut;//ci : tlut tmem byte address | tlut format << 20
};
bool tex_map_get(const tex_ctx* t, u32 map, tex_map_src* out);

//golden vectors (sw/sw_gold.cpp , off the normal path) : called when the cache decodes a ram texture , w/ the
//ram bytes it read [lo , hi)
extern void (*tex_ram_read_hook)(u32 lo, u32 hi);

//whole texture decode , for tests / other backends : w x h of fmt at ram pa -> out (w*h*4 , r g b a , row major)
//ci formats take the palette (tlut_fmt) from tmem byte address tlut_tmem
void tex_decode_rgba(u32 fmt, u32 pa, u32 w, u32 h, u32 tlut_fmt, u32 tlut_tmem, u8* out);
