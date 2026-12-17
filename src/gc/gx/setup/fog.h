#pragma once
#include "types.h"
#include "setup.h"

//fog unit (pe) , what a wii does , measured (docs/hw/GX_RASTER.md) . integers , shared by every renderer
//reads : snapshot bp : BP_FOG* , BP_FOG_RANGE*
//
//one factor a 2x2 quad . numbers are 12 bit mantissas : m 2^(e - 138) , m 2048-4095 or 0 , the format of a and c
//(BP_FOG0 , +3 : sign 19 , e 11-18 , m 0-10 , 0 only when both are) , products are cut to 12 bits
//  z : the plane at the quad's center when all 4 pixels are covered , else at one of the covered ones (gx_fog_z) ,
//    + 1/2 , floor . covered : after the scissor and early z , the alpha test and late z don't matter . field mask :
//    not measured . w/ a z texture : the smallest sum of the covered pixels (tev/)
//  ze : ortho a z (z's top 12 bits) , else den = (b - (z >> bsh)) & 0xFFFFFF , top 12 bits dm , a round(2^23 / dm) .
//    den 0 : f = 0 or the largest by the sign of a (a = 0 : ze = 0 , only seen once)
//  range adjust : ze K , K 4.8 lerped between the registers every 32 pixels of |quad center - center| , 1 at the
//    center , the last register from 320 up . K = 0 acts as 1/4096 (1/16 of 4.8's last bit)
//  f = ze - c , 11 bits , clamped , the sum w/ 3 low bits (the last sticky) , rounded up only on a carry w/ all 3 set .
//    a sum past the exponent range gives 0 on a wii (one case seen) , the largest here
//  type : 1 2 3 linear , 4 exp 255 - E(f) , 5 exp2 255 - E(f^2) , 6 backexp E(1 - f) , 7 backexp2 E((1 - f)^2) ,
//    E(x) = 2^-8x from a table of 8 bits
//  F 8 bits is used as F + (F >> 7) , 0-256 : (c (256 - F) + fog F + 128) >> 8 , rgb
struct gx_fog
{
	u32 type;//0 off
	bool ortho, range;
	u32 am, as, cm, cs;//mantissa (0 or w/ the 2048) , sign
	s32 ae, ce;//e
	u32 b, bsh;
	s32 center;//su pixels
	u32 k[11];//[0] : 256 , the center's
	s32 clr[3];
};
extern const u8 gx_fog_exp[256];
void gx_fog_setup(gx_fog* f, const gx_snap* st);
//efb x (any of the quad's) , ofs_x : the scissor offset , z 24 bit -> 0-256
u32 gx_fog_factor(const gx_fog* f, s32 x, s32 ofs_x, u32 z);

//a quad's z for the fog , from the z plane values v (2^-15 units , setup.h) : 0-3 pixels , 4 center , + 1/2 ; 5 the
//center w/o it
#define GX_FZ_C 4
#define GX_FZ_FLOOR 5
//the plane is 46 bits (setup.h : covered pixels fit , the center of a sliver's quad that isn't full may wrap (*))
static INLINE u32 gx_fz_clamp(u64 v)
{
	return gx_z_clamp((s64)(v << 18) >> 18);
}
//c the quad's value w/o the pixel offsets o (gx_pl_ofs)
static INLINE void gx_fz_set(u32 zf[6], s64 c, const s64 o[4])
{
	for (u32 i = 0; i < 4; i++)
		zf[i] = gx_fz_clamp((u64)c + (u64)o[i] + 0x4000);
	zf[GX_FZ_C] = gx_fz_clamp((u64)c + 0x4000);
	zf[GX_FZ_FLOOR] = gx_fz_clamp((u64)c);
}
//which one , m : covered pixels
static const u8 gx_fz_rep[16] = { 0, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 1, 2, 2, 3, 4 };
static INLINE u32 gx_fog_z(const u32 zf[6], u32 m)
{
	return zf[gx_fz_rep[m]];
}
