#pragma once
#include "types.h"

//multipliers as the fpga has them (cyclone v : a block is one 27x27 or two 18x18) , every product of the setup unit ,
//the isp walker and the tsp attribute unit goes through mul() , which counts it and checks that the operands fit their
//ports . a port width : n signed bits , -n unsigned . adders , shifts and products by constants aren't counted
enum
{
	MU_SU,//setup unit : per triangle
	MU_SU_C,//per color channel
	MU_SU_T,//per texcoord
	MU_ISP,//walker start : per prim and tile
	MU_ATT,//attribute start : per prim and tile w/ spans
	MU_DIV,//texcoord divide : per pixel
	MU_TEX,//texture filter
	MU_IND,//indirect matrices
	MU_TEV,//combiner
	MU_FOG,//fog factor : per quad
	MU_PE,//fog and blend of the colors
	MU_CP,//copies
	MU_N
};
struct mdl_mstat
{
	u64 n[MU_N][2];//18x18 , 27x27
	u32 wide;//operands that didn't fit
	u64 div[2][2];//divides by [pixel not covered][second pass]
};
extern mdl_mstat mdl_ms;

static INLINE bool mdl_fits(s64 v, s32 w)
{
	return w < 0 ? v >= 0 && (w == -64 || !((u64)v >> -w)) : v == (s64)((u64)v << (64 - w)) >> (64 - w);
}

static INLINE s64 mul(u32 u, s64 a, s32 wa, s64 b, s32 wb)
{
	bool big = wa > 18 || wa < -18 || wb > 18 || wb < -18;
	if (!mdl_fits(a, wa) || !mdl_fits(b, wb) || wa > 27 || wa < -27 || wb > 27 || wb < -27)
		mdl_ms.wide++;
	mdl_ms.n[u][big]++;
	return (s64)((u64)a * (u64)b);
}

//the low w bits (48 at most) of a two's complement v times b (wb bits) : 27 + 18 bits of v . a rest of up to 3 bits is
//rows of adders (only b mod 8 counts there)
static INLINE u64 mulw(u32 u, u64 v, u32 w, s64 b, s32 wb)
{
	v &= ~(u64)0 >> (64 - w);
	if (w <= 27)
		return (u64)mul(u, (s64)v, -(s32)w, b, wb);
	u32 n = w - 27 < 18 ? w - 27 : 18;
	u64 r = (u64)mul(u, (s64)(v & 0x7FFFFFF), -27, b, wb);
	r += (u64)mul(u, (s64)(v >> 27 & 0x3FFFF), -(s32)n, b, wb) << 27;
	return r + ((v >> 45) * ((u64)b & 7) << 45);
}

static INLINE s64 mdl_sx(u64 v, u32 w)
{
	return (s64)(v << (64 - w)) >> (64 - w);
}
//a value kept in w bits , signed / unsigned : what doesn't fit is lost , so a width that's too small gives other pixels
static INLINE s32 cuts(s32 v, u32 w)
{
	return (s32)((u32)v << (32 - w)) >> (32 - w);
}
static INLINE u32 cutu(u32 v, u32 w)
{
	return v & ~0u >> (32 - w);
}
