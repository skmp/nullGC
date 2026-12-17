#pragma once
#include "types.h"

//the flipper's reciprocal , 1/w in the xf and 1/area in the setup unit , as measured on a wii (docs/hw/GX_RASTER.md) :
//a 64 segment linear table (15 bit guess) + one newton step w/ a ones' complement instead of the negate ,
//so it's never above 1/a : 1/1.0 = 1 - 2^-24
extern const u16 gx_rcp_tab[64][2];//base , slope

//1/a first guess , a 1.24 (2^24 .. 2^25 - 1) , 2^-15
static INLINE u32 gx_rcp_guess(u32 a)
{
	u32 f = (a >> 10) - 16384;
	return (gx_rcp_tab[f >> 8][0] * 256u - gx_rcp_tab[f >> 8][1] * (f & 255)) >> 8;
}

//the xf's : 24 bit mantissa , 2^-24 (2^23 .. 2^24 - 1)
static INLINE u32 gx_rcp_xf(u32 a)
{
	u32 g = gx_rcp_guess(a);
	return (u32)((g * ((((u64)1 << 40) - 1 - (u64)a * g) >> 14)) >> 16);
}

//the setup unit's : 25 bits , 2^-25 (2^24 .. 2^25 - 1)
static INLINE u32 gx_rcp_su(u32 a)
{
	u32 g = gx_rcp_guess(a);
	return (u32)((g * ((((u64)1 << 40) - 1 - (u64)a * g) >> 13)) >> 16);
}

//the texcoord divide's , per pixel : a 32 segment table (13 bit guess) and one newton step , m : 21 bits (2^20 .. 2^21 - 1)
//-> floor(2^41 / m) or 1 less (for 233669 of the 2^20) , 2^20 .. 2^21 - 1
extern const u16 gx_rcp_px_tab[32][2];//base , slope
static INLINE u32 gx_rcp_px(u32 m)
{
	const u16* s = gx_rcp_px_tab[m >> 15 & 31];
	u32 g = (s[0] * 128u - s[1] * (m >> 8 & 127)) >> 7;
	return (u32)((g * ((((u64)1 << 34) - 1 - (u64)m * g) >> 11)) >> 14);
}
