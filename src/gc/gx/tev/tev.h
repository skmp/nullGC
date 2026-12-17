#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"
#include "gc/gx/tex/tex.h"

//texture environment (module tev/ , sw renderer , gx thread) : per pixel combiner on 2x2 quads
//texture coordinates -> indirect stages (4 , matrices , bias , wrap , add prev) -> texture samples
//(tex_sample) -> 16 color/alpha stages (all ops incl compares , bias/scale/clamp , konst , swap tables ,
//ras/tex/konst/prev/reg inputs) -> z texture -> alpha test
//
//reads : snapshot bp : BP_GENMODE (stage/ind stage counts) , BP_IND_* , BP_TEV_ORDER ,
//        BP_TEV_COLOR/ALPHA , BP_TEV_KSEL , BP_ALPHA_TEST , BP_ZTEX0/1 ; the tev/konst regs (0xE0-0xE7)
//        from st->tevreg (both sets , gx_types.h)
//consumes : gx_quad (gx_types.h , raster output : coverage , z , colors , texcoords in texels)
//produces : gx_quad_out (color , z , mask & alpha test) ; fog / blending / z test are the pe (sw/)
//texcoords become fixed point w/ GX_TC_FRAC fraction bits before indirect math and tex_sample
//
//the integer model (widths , rounding) is described at the top of tev.cpp

struct tev_ctx;
tev_ctx* tev_create();
void tev_destroy(tev_ctx* t);
//decode the tev state from st (call when st->seq changed)
void tev_setup(tev_ctx* t, const gx_snap* st);
//one quad , textures through tx (set up from the same snapshot)
void tev_shade(const tev_ctx* t, const tex_ctx* tx, const gx_quad* in, gx_quad_out* out);

//texture sampling , tex_sample unless a test installs its own (fake textures w/ known coordinates)
typedef void tev_sampler(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4]);
void tev_set_sampler(tev_ctx* t, tev_sampler* fn);
//samples w/ tex_sample (no test sampler)
bool tev_sampler_default(const tev_ctx* t);

//sw fast paths (the same bits as w/o them) :
//on (default) and sampling w/ tex_sample , a stage whose texels no input reads (nor the z texture) doesn't
//sample , it tex_touch-es the map instead (the cache sees the same calls) . a test sampler (its calls may be
//the point , the fpga model's timing) always samples
void tev_set_fast(tev_ctx* t, bool on);
//what a quad's output depends on (from tev_setup)
struct tev_deps
{
	u32 tc;//texcoords (bit c) the samples made read : indirect stages , stages whose texels are used (+ add prev chains)
	u32 ras;//color channels (bit c) an input of a stage reads (ras color / alpha)
	u32 zop;//z texture : 1 add , 2 replace , else none
	bool tex;//a tev_shade samples or touches a map
};
void tev_get_deps(const tev_ctx* t, tev_deps* d);
//every pixel w/ the same ras colors gets the same tev output (color , alpha test , z when zop 2) : tex_sample ,
//no indirect stages , no z texture add , every sampled map tex_map_flat
bool tev_flat(const tev_ctx* t, const tex_ctx* tx);
//the cache side of one tev_shade (what it would sample , in its order , tex_touch)
void tev_touch(const tev_ctx* t, const tex_ctx* tx);
//the sw deferred queue (sw/sw_par.cpp) : t copied (a tev_shade w/ the copy is one w/ t)
void tev_copy(tev_ctx* d, const tev_ctx* s);
//the maps a tev_shade samples or touches , in its order (indirect stages , then stages w/ a texture) , out 20
u32 tev_maps(const tev_ctx* t, u8* out);
//every map tev_shade samples or touches has its image w/o the cache changing (tex_resolve) , so tev_shade w/ a
//tex_copy of tx only reads . false : some map would decode , or a test sampler
bool tev_resolve(const tev_ctx* t, const tex_ctx* tx);

//sw trace (sw/sw_trace.cpp) : the samples tev_shade makes for a quad , in call order : the indirect stages
//(ind 1) , then the tev stages w/ a texture . dep : the coordinates depend on an indirect texel (an offset
//from ind stage bt , or add prev chained from such a stage)
#define TEV_FETCH_MAX 20
struct tev_fetch
{
	u8 ind, idx, map, coord;
	u8 dep, bt;
};
u32 tev_fetch_plan(const tev_ctx* t, tev_fetch* out);
//the alpha test can kill pixels (not always pass)
bool tev_atest_kills(const tev_ctx* t);
