#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"

//triangle setup , 32x32 tile binning and the per pixel fixed point model (module setup/ , gx thread) ,
//shared by every renderer : the sw backend runs the per pixel functions below , the webgpu backend
//uploads the gx_prim records + tile lists and its wgsl does the same integer math (gx/webgpu/wgsl/raster.wgsl) ,
//the fpga will too . setup (per triangle) may use floats (plain ieee , no fma) , every per pixel step is
//integer and only needs 32 bit ops + 64 bit add/sub/shift/compare , 32x32->64 multiplies and 64/32 divides
//(two 32 bit limbs on the gpu) , so all renderers give the same bits
//
//reads : snapshot bp : BP_SCISSOR_TL/BR/OFS , BP_GENMODE (texgens , colors) , BP_TC_SCALE ; fog : BP_FOG* ,
//BP_FOG_RANGE*
//
//coordinates : efb pixels , efb = su pixel - scissor offset (2 * BP_SCISSOR_OFS , x bits 0-9 , y 10-19) ,
//scissor BP_SCISSOR_TL/BR (su pixels , +342 bias , inclusive) , compared before the offset
//
//edges : e_k = (b - a) x (p - a) for the edge a -> b opposite vertex k , p the pixel center (px * 16 + 8 ,
//12.4) , counter clockwise after setup (a clockwise triangle swaps v1 , v2) . a pixel is in when every
//e_k + bias_k >= 0 (bias -1 unless top/left : top left fill rule) . the vertices are inside the guard band
//(xf , 0-2047 su pixels + line widths) , so for any pixel of the bbox +- 1 |e_k| < 2^31 and the area
//A = e0 + e1 + e2 < 2^31 : an edge value is e_ref + dx * (px - x0) + dy * (py - y0) in 32 bit two's
//complement (intermediate wrap is harmless , the result fits)
//
//attributes (pixel p , edge values e_k) :
//  z (linear in screen space) : Z_k = window z * 16 rounded (clamped +-2^26) , Nz = sum e_k Z_k (s64) ,
//    z = clamp((divs(Nz , A , 2^30) + 8) >> 4 , 0 , 0xFFFFFF)
//  perspective weights : b_k = e_k n_k (s64) , n_k = round(2^30 wmin / w_k) (1 .. 2^30 , all 1 when some
//    w <= 0 : linear) ; s = max(0 , bits(max |b_k|) - 29) , bn_k = b_k >> s (arithmetic) , D = sum bn_k ;
//    D <= 0 (outside the triangle) : the same w/ b_k = e_k , still <= 0 : bn = (1 , 0 , 0)
//  colors : C_k = round(clamp(color , 0 , 255) * 256) , c = clamp((divs(sum bn_k C_k , D , 2^30) + 128) >> 8 ,
//    0 , 255)
//  texcoords (s/q , t/q in texels , BP_TC_SCALE folded in) : per triangle and coordinate one exponent Es puts
//    max |s_k scale_s| , |t_k scale_t| , |q_k| in [2^29 , 2^30) , q gets Eq = Es + dsh , dsh = min(the shift
//    that puts max |q_k| in [2^29 , 2^30) - Es , 15) (q all 0 : 0) ; S_k = round(s_k scale_s 2^Es) , T_k alike ,
//    Q_k = round(q_k 2^Eq) ; Ns = sum bn_k S_k , Nq = sum bn_k Q_k (s64) ; Nq = 0 -> 0 ; else (signs so Nq > 0)
//    sh = max(0 , bits(Nq) - 31) , d = Nq >> sh , n = Ns 2^dsh >> sh (sh < dsh : Ns clamped to +-2^47 first) ;
//    n >= d 2^17 -> 2^24 - 1 , n < -d 2^17 -> -2^24 ,
//    else clamp((floor(n 2^13 / d) + 1) >> 6 , -2^24 , 2^24 - 1) : s17.7 texels (GX_TC_FRAC) , the + 1 at 13
//    fraction bits makes values the truncations left a hair below a 1/128 step land on it . q's own exponent
//    keeps projective coordinates far from 0 accurate (s/q ~R texels : error ~R^2 2^-45 texel , one shared
//    exponent gave ~R^2 2^-31) ; a power of 2 q gives the same bits as one shared exponent
//  precision : extreme w ratios over a triangle (~1e6 and up : the n_k >= 1 clamp , the 29 bit weights drop
//    low bits of the small terms) cost up to ~10/128 texel on rare pixels , far below anything visible
//  divs(n , d , lim) = clamp(floor(n / d) , -lim , lim) , d > 0 ; bits(v) = 0 for 0 , else floor(log2 v) + 1
//every pixel of a covered 2x2 quad gets the 4 pixels' attributes (outside ones extrapolated , tex lod)

#define GX_TILE 32
#define GX_EFB_W 640
#define GX_EFB_H 528
#define GX_TILES_X ((GX_EFB_W + GX_TILE - 1) / GX_TILE)
#define GX_TILES_Y ((GX_EFB_H + GX_TILE - 1) / GX_TILE)
#define GX_TILES (GX_TILES_X * GX_TILES_Y)

//raster state from a snapshot
struct gx_rs
{
	s32 ofs_x, ofs_y;//scissor offset , efb = su - ofs
	s32 sc_x0, sc_y0, sc_x1, sc_y1;//efb scissor , inclusive , clamped to the efb
	u32 ntex, ncol;
	u32 tcs[8][2];//BP_TC_SCALE size (+1)
};
void gx_rs_setup(gx_rs* rs, const gx_snap* st);
static INLINE bool gx_rs_empty(const gx_rs* rs)
{
	return rs->sc_x0 > rs->sc_x1 || rs->sc_y0 > rs->sc_y1;
}

//one triangle , all integers (u32 words , the gpu reads them as is , GX_PRIM_W_* offsets)
#define GX_PF_NTEX 0x0F//flags bits 0-3 : texcoords
#define GX_PF_NCOL_SH 4//4-5 : colors
#define GX_PF_LINEAR 0x40//no usable w : linear weights
#define GX_PF_TC0 0x100//bit 8 + t : texcoord t is 0 everywhere
struct gx_prim
{
	s32 x0, y0, x1, y1;//pixel bbox , efb , scissored , inclusive ; (x0 , y0) is the reference pixel
	s32 e[3];//edge k at the reference pixel's center
	s32 dx[3], dy[3];//edge k step per pixel
	u32 bias;//bit k : edge k is not top/left (needs e_k >= 1)
	u32 area;//e0 + e1 + e2 > 0
	u32 st;//backend's state index (webgpu : the snapshot slot)
	u32 flags;
	u32 n[3];//perspective weights
	s32 z[3];
	s32 c[2][4][3];//[chan][r g b a][vertex]
	s32 t[8][3][3];//[coord][s t q][vertex]
	u32 tsh;//bits t * 4 + 0-3 : texcoord t's q exponent - its s , t exponent (0-15)
};
#define GX_PRIM_WORDS (sizeof(gx_prim) / 4)
#define GX_PRIM_W_E 4
#define GX_PRIM_W_DX 7
#define GX_PRIM_W_DY 10
#define GX_PRIM_W_BIAS 13
#define GX_PRIM_W_AREA 14
#define GX_PRIM_W_ST 15
#define GX_PRIM_W_FLAGS 16
#define GX_PRIM_W_N 17
#define GX_PRIM_W_Z 20
#define GX_PRIM_W_C 23
#define GX_PRIM_W_T 47
#define GX_PRIM_W_TSH 119

//false : nothing to draw (degenerate , outside the scissor)
bool gx_prim_setup(const gx_rs* rs, const gx_tri* t, gx_prim* p);

//tile lists : tile b's prims are idx[start[b] .. start[b] + count[b]) , in prim order
struct gx_bins
{
	u32 start[GX_TILES], count[GX_TILES];
	u32* idx;
	u32 n, cap;
	u32 lo, hi;//tiles w/ prims are in [lo , hi] (lo > hi : none)
};
void gx_bins_init(gx_bins* b);
void gx_bins_free(gx_bins* b);
//bins prims p[0 .. n)
bool gx_bin(gx_bins* b, const gx_prim* p, u32 n);

//per pixel (the reference model of the gpu code)
void gx_px_edges(const gx_prim* p, s32 px, s32 py, s32 e[3]);
static INLINE bool gx_px_in(const gx_prim* p, const s32 e[3])
{
	return e[0] >= (s32)(p->bias & 1) && e[1] >= (s32)(p->bias >> 1 & 1) && e[2] >= (s32)(p->bias >> 2 & 1);
}
u32 gx_px_z(const gx_prim* p, const s32 e[3]);
//normalized perspective weights , returns D
s32 gx_px_weights(const gx_prim* p, const s32 e[3], s32 bn[3]);
s32 gx_px_color(const s32 c[3], const s32 bn[3], s32 d);
void gx_px_tc(const s32 t[3][3], const s32 bn[3], u32 dsh, s32 out[2]);

s32 gx_divs(s64 n, s32 d, s32 lim);
u32 gx_bits64(u64 v);

//fog (pe , per pixel) :
//  a , c (BP_FOG0 , +3) : sign 19 , exponent 11-18 , mantissa 0-10 : (-1)^s (2048 + m) 2^(e - 138) , e = 0 : 0
//  ze , 20 fraction bits , saturated +-2^48 :
//    ortho : ma z 2^(ea + bsh - 142) (= a 2^bsh z / 2^24)
//    perspective : den = bmag - (z >> bsh) , den <= 0 : +2^48 (any sign) ; else k = ea - 94 ,
//      floor(ma 2^min(k , 40) / den) << max(k - 40 , 0) (= a 2^24 / den) , k < 0 : floor(ma / den) >> -k
//    then the sign of a ; range adjust : ze = (ze k_i) >> 8 , i = min(|x + ofs_x - center| >> 5 , 9)
//  f = clamp(ze - c (c alike , 20 fraction bits , saturated , toward 0) , 0 , 2^20)
//  factor (0-256) : linear (f 256 + 2^19) >> 20 ; exp 256 - r(2^-x) x = 8f , exp2 x = 8 (f^2 >> 20) ,
//    backexp r(2^-x) x = 8 (2^20 - f) , backexp2 x = 8 ((2^20 - f)^2 >> 20) ; 2^-x (x 20 fraction bits) in
//    1.31 : 2^31 , times GX_FOG_T[j] >> 31 for each set fraction bit j (2^-j) , >> the integer part ,
//    r(g) = (g + 2^22) >> 23
struct gx_fog
{
	u32 type;//0 off , 2 linear , 4 exp , 5 exp2 , 6 backexp , 7 backexp2
	bool ortho, range;
	u32 as, am, ae;//a : sign , mantissa (w/ the 2048) , exponent ; am 0 : a = 0
	s64 c;//20 fraction bits
	s32 bmag;
	u32 bsh;
	s32 center;//su pixels
	u32 k[10];
	s32 clr[3];
};
extern const u32 gx_fog_t[21];
void gx_fog_setup(gx_fog* f, const gx_snap* st);
//efb x , ofs_x : the scissor offset , z 24 bit -> 0-256
u32 gx_fog_factor(const gx_fog* f, s32 x, s32 ofs_x, u32 z);
