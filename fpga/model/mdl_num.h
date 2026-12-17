#pragma once
#include "types.h"

//multipliers as the fpga has them (cyclone v : a block is one 27x27 or two 18x18) , every product of the setup unit ,
//the isp walker and the tsp attribute unit goes through mul() , which counts it and checks that the operands fit their
//ports . a port width : n signed bits , -n unsigned . adders , shifts and products by constants aren't counted
enum
{
	MU_SU,//setup unit : per triangle
	MU_SU_C,//per color channel
	MU_SU_TA,//per texcoord , no divide
	MU_SU_TP,//w/ a divide
	MU_ISP,//walker start : per prim and tile
	MU_ATT,//attribute start : per prim and tile w/ spans
	MU_DIV,//texcoord divide : per pixel
	MU_N
};
struct mdl_mstat
{
	u64 n[MU_N][2];//18x18 , 27x27
	u32 wide;//operands that didn't fit
	u64 sb[2][43];//the divide's s / t operand : signed bits it needed , [pixel not covered]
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

//the low w bits of a two's complement v times b (wb bits) , 27 bits of v at a time
static INLINE u64 mulw(u32 u, u64 v, u32 w, s64 b, s32 wb)
{
	u64 r = 0;
	for (u32 i = 0; i < w; i += 27)
	{
		u32 n = w - i < 27 ? w - i : 27;
		r += (u64)mul(u, (s64)(v >> i & (((u64)1 << n) - 1)), -(s32)n, b, wb) << i;
	}
	return r;
}

static INLINE s64 mdl_sx(u64 v, u32 w)
{
	return (s64)(v << (64 - w)) >> (64 - w);
}
