#pragma once
#include "types.h"
#include "gc/gx/gx_types.h"

//triangle setup , 32x32 tile binning and the per pixel fixed point model (module setup/ , gx thread) ,
//shared by every renderer : the sw backend runs the per pixel functions below , the webgpu backend
//uploads the gx_prim records + tile lists and its wgsl does the same integer math (gx/webgpu/wgsl/raster.wgsl) ,
//the fpga will too . everything here is integer (the vertex floats are taken apart bit by bit) : per triangle 32x32->64
//multiplies , per pixel adders (+ shifts , clamps) and for a texcoord w/ a perspective divide one reciprocal and two
//products , so all renderers give the same bits
//
//the model is what a wii does , measured (docs/hw/GX_RASTER.md : what is exact on held out data , what isn't , no
//gamecube has confirmed it) : coverage , z , colors bit exact , texcoords exact when w is equal , w/ a divide close .
//marked (*) : not measured , our choice
//
//reads : snapshot bp : BP_SCISSOR_TL/BR/OFS , BP_GENMODE (texgens , colors) , BP_TC_SCALE ; fog : BP_FOG* ,
//BP_FOG_RANGE*
//
//coordinates : su (gx_types.h) , 1/12 px . efb pixel = su pixel - scissor offset (2 * BP_SCISSOR_OFS , x bits 0-9 , y
//10-19 , so always even : su and efb quads are the same) , scissor BP_SCISSOR_TL/BR (su pixels , +342 bias , inclusive) ,
//compared before the offset
//
//coverage : the sample is the pixel center , 12 px + 6 . e_k = (b - a) x (p - a) for the edge a -> b opposite vertex k
//(v1 , v2 swapped when the area is negative) , a pixel is in when every e_k + bias_k >= 0 (bias -1 unless top/left : top
//left fill rule) . for any pixel of the bbox +- 1 |e_k| < 2^31 : an edge value is e_ref + dx (px - x0) + dy (py - y0) in
//32 bit two's complement (intermediate wrap is harmless , the result fits)
//
//planes : v0 is the triangle's first vertex (the original order , not swapped) , (xk , yk) su 1/12 px
//  A = (x1 - x0)(y2 - y0) - (x2 - x0)(y1 - y0) , ex = floor(log2 |A|) , m = sign(A) gx_rcp_su(|A| as 1.24 , lower bits
//  dropped) , w(n) = (n m) >> 15 (2^-(ex + 10)) , d1 = q1 - q0 , d2 = q2 - q0 ,
//  nx = d1 w(y2 - y0) + d2 w(y0 - y1) , ny = d1 w(x0 - x2) + d2 w(x1 - x0) ,
//  slopes Sx = nx >> (ex - 5) , Sy alike : 2^-15 q a 1/12 px (>> : floor , a negative count shifts left)
//  constant b (1/2 q) = 2 q0 + ((-Sx x0 - Sy y0) >> 14) , colors use 2^-31 slopes : ((-nx >> (ex - 21)) x0 ..) >> 30
//  z , colors , at su pixel (X , Y) , from the center of its quad :
//    v = (b + o) / 2 + Sx 12 (X | 1) + Sy 12 (Y | 1) , o = (+-6 (Sx >> c) +-6 (Sy >> c)) >> (14 - c) , + for odd X / Y ,
//    c = 10 for z , 11 for colors ; the value is floor(v) clamped to 0 .. 0xFFFFFF , 0-255
//    q : floor(window z) clamped , floor(color) clamped , 8 bits . colors are linear in screen space
//  texcoords , at the center of the quad's even pixel :
//    v = (b + o) / 2 + Sx (12 (X & ~1) + 6) + Sy (12 (Y & ~1) + 6) , o = (12 (X & 1) (Sx >> 3) + 12 (Y & 1) (Sy >> 3)) >> 11
//a gx_pl / gx_plc is a plane in 2^-15 units at the bbox's first quad : k (the value w/o o) , Sx , Sy , so for quad (i , j) from
//there v = k + 24 i Sx + 24 j Sy + (o << 14) , all mod 2^64 (mod 2^32 for colors) , >> 15 at the end . (o << 14) is
//(+-6 (Sx & ~(2^c - 1)) +-6 ..) & ~0x3FFF
//widths : su 14 bits , deltas 15 + sign , |A| 29 , m 25 + sign , w 25 + sign , nx 52 , slopes up to 2^54 (z , texcoords :
//an area of 1/144 px2) , 2^37 (colors : stored mod 2^32) . at covered pixels |v| < 2^47 for z and texcoords (the weights'
//cut can put a sliver's plane 2^31 z units off) , < 2^31 for colors (2^16 levels off at most) , so z needs 48 bit adders ,
//colors 32 ; texcoords of uncovered pixels (lod) can need 60 on such slivers (64 here) . what the hw does past its own
//widths isn't known
//
//texcoords (s/q , t/q in texels , the BP_TC_SCALE size n folded in) , plane integers per coordinate (s , t apart) :
//  no divide (GX_PF_TCA : w the same at the 3 vertices and q too) : q 1 : exact on the wii . else s rcp(q) for s (*)
//    T = trunc(|s| 2^20) , only the top 24 bits from |s| = 16 up , u = the weight of its last bit there (1 below) ,
//    P = T n for s >= 0 , -(T + u) n for s < 0 (0 for T = 0) , 18 integer bits of it stay : s wraps to +-131072 texels ,
//    K = 14 - max(0 , floor(log2(max |s n| , wrapped)) - 9) fraction bits (7 at least) , hi = min(15 , K + 2) ,
//    S = (P >> (20 - hi)) - (P > 0) , then >> (hi - K)
//    s17.7 texels = plane >> (K + 8) , when the largest wrapped |s n| is 65536 or more >> (K + 9) , so half the
//    coordinate : tk has K + 1 then , the pixels do nothing special
//  else W_k = rcp(w_k) , Q_k = W_k q_k (q != 1 : (*) , s t q first scaled by a power of 2 , the largest |q| in (0.5 , 1]) ,
//    W , Q scaled by one power of 2 so that the largest |Q| is in (0.5 , 1] ,
//    s' = T , (T + u) for s < 0 , times W cut to 24 bits , to 2^-28 , K from max |s n W| , hi = K + 6 (19 max) ,
//    S = the same floor / - 1 from 2^-28 (P = 0 : -1) ; the q plane is trunc(Q 2^24) . the wrap and the half of 65536
//    texels up are only measured w/o a divide , here they go by s n W (*)
//    per pixel : qm = |q| cut to 21 bits , r = floor(2^41 / qm) , s17.7 = floor((s >> 14) r 2^..) (gx_px_tc) , q = 0 : 0
//    approximate : 0.07% of the wii's pixels differ by a rounding step (held out , docs/hw/GX_RASTER.md)
//  s17.7 results saturate to +-2^24 (*)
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

//planes , 2^-15 units , k at the bbox's first quad (x0 & ~1 , y0 & ~1) , slopes a 1/12 px
struct gx_pl
{
	u32 k[2], sx[2], sy[2];//64 bits , lo hi
};
struct gx_plc
{
	s32 k, sx, sy;
};

//one triangle , all integers (u32 words , the gpu reads them as is , GX_PRIM_W_* offsets)
#define GX_PF_NTEX 0x0F//flags bits 0-3 : texcoords
#define GX_PF_NCOL_SH 4//4-5 : colors
#define GX_PF_TC0 0x100//bit 8 + t : texcoord t is 0 everywhere
#define GX_PF_TCA 0x10000//bit 16 + t : texcoord t has no divide (its q plane is 0)
struct gx_prim
{
	s32 x0, y0, x1, y1;//pixel bbox , efb , scissored , inclusive ; (x0 , y0) is the edges' reference pixel
	s32 e[3];//edge k at the reference pixel's center
	s32 dx[3], dy[3];//edge k step per pixel
	u32 bias;//bit k : edge k is not top/left (needs e_k >= 1)
	u32 st;//backend's state index (webgpu : the snapshot slot)
	u32 flags;
	gx_pl z;
	gx_plc c[2][4];//[chan][r g b a]
	u32 tk[2];//K (+ 1 : halved) , 4 bits : texcoord t's s at bit t * 4 of tk[0] , t of tk[1]
	gx_pl t[8][3];//[coord][s t q]
};
#define GX_PRIM_WORDS (sizeof(gx_prim) / 4)
#define GX_PRIM_W_E 4
#define GX_PRIM_W_DX 7
#define GX_PRIM_W_DY 10
#define GX_PRIM_W_BIAS 13
#define GX_PRIM_W_ST 14
#define GX_PRIM_W_FLAGS 15
#define GX_PRIM_W_Z 16
#define GX_PRIM_W_C 22
#define GX_PRIM_W_TK 46
#define GX_PRIM_W_T 48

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

//per pixel (the reference model of the gpu code) , efb pixels
void gx_px_edges(const gx_prim* p, s32 px, s32 py, s32 e[3]);
static INLINE bool gx_px_in(const gx_prim* p, const s32 e[3])
{
	return e[0] >= (s32)(p->bias & 1) && e[1] >= (s32)(p->bias >> 1 & 1) && e[2] >= (s32)(p->bias >> 2 & 1);
}
u32 gx_px_z(const gx_prim* p, s32 px, s32 py);
//channel c component j
s32 gx_px_color(const gx_prim* p, u32 c, u32 j, s32 px, s32 py);
//texcoord t , s17.7
void gx_px_tc(const gx_prim* p, u32 t, s32 px, s32 py, s32 out[2]);

static INLINE s64 gx_s64(const u32 v[2])
{
	return (s64)((u64)v[1] << 32 | v[0]);
}

//the offsets (o << 14) of a quad's pixels , c : the slope bits dropped
static INLINE s64 gx_pl_ofs(s64 sx, s64 sy, u32 c, u32 i)
{
	u64 m = ~(((u64)1 << c) - 1);
	u64 x = ((u64)sx & m) * 6, y = ((u64)sy & m) * 6;
	return (s64)(((i & 1 ? x : 0 - x) + (i & 2 ? y : 0 - y)) & ~(u64)0x3FFF);
}
#define GX_PL_Z 10
#define GX_PL_C 11
//texcoords
static INLINE s64 gx_pl_ofs_t(s64 sx, s64 sy, u32 i)
{
	u64 x = ((u64)sx & ~(u64)7) * 12, y = ((u64)sy & ~(u64)7) * 12;
	return (s64)(((i & 1 ? x : 0) + (i & 2 ? y : 0)) & ~(u64)0x3FFF);
}

static INLINE u32 gx_z_clamp(s64 v)
{
	v >>= 15;
	return v < 0 ? 0 : v > 0xFFFFFF ? 0xFFFFFF
	                                : (u32)v;
}
static INLINE s32 gx_c_clamp(s32 v)
{
	v >>= 15;
	return v < 0 ? 0 : v > 255 ? 255
	                           : v;
}

//plane values -> s17.7 , no divide
static INLINE s32 gx_tc_sat(s64 v)
{
	const s64 l = 1 << 24;
	return (s32)(v < -l ? -l : v > l - 1 ? l - 1
	                                     : v);
}
static INLINE s32 gx_tc_aff(s64 v, u32 k)
{
	return gx_tc_sat(v >> (k + 8));
}
//the divide : q's reciprocal (*e : its exponent , q != 0) , 21 bits (2^21 for a q of 2^n)
static INLINE u32 gx_tc_rcp(s64 q, u32* e)
{
	u64 a = q < 0 ? 0 - (u64)q : (u64)q;
	u32 n = 64 - (u32)__builtin_clzll(a);
	*e = n;
	//2^41 / qm , qm 21 bits : a quotient is never closer than 2^-21 under an integer , f64 gets every floor right
	return (u32)(2199023255552.0 / (f64)(u32)(n > 21 ? a >> (n - 21) : a << (21 - n)));
}
//s / q : s a plane value w/ k fraction bits , r , e from gx_tc_rcp
static INLINE s32 gx_tc_mul(s64 s, bool qneg, u32 r, u32 e, u32 k)
{
	const s64 l = (s64)1 << 40;
	s >>= 14;
	s = s < -l ? -l : s > l ? l
	                        : s;
	s = (qneg ? -s : s) * (s64)r;
	s32 sh = (s32)(k + e) - 25;
	if (sh >= 0)
		return gx_tc_sat(s >> (sh > 63 ? 63 : sh));
	return gx_tc_sat((s64)((u64)(s64)gx_tc_sat(s) << -sh));
}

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
