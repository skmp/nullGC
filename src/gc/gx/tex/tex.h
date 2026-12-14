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

//whole texture decode , for tests / other backends : w x h of fmt at ram pa -> out (w*h*4 , r g b a , row major)
//ci formats take the palette (tlut_fmt) from tmem byte address tlut_tmem
void tex_decode_rgba(u32 fmt, u32 pa, u32 w, u32 h, u32 tlut_fmt, u32 tlut_tmem, u8* out);
