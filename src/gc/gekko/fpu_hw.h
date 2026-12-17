#pragma once
//the fpu as the hardware does it , integers only (fpu_hw.cpp) , docs/hw/FPU.md has the rules and how they were measured
//cpu_ops_fp.cpp / cpu_ops_ps.cpp do the common cases on the host fpu and come here for the rest , both give the same bits
#include "cpu_ops_common.h"

//any arithmetic , estimate , move , merge or ps compare (opcodes 4 59 63) on the context : results , fpscr , cr ,
//the enabled exception . not for fmr .. , fctiw , fcmp , mffs (cpu_ops_fp.cpp has all of those)
void fpu_op(u32 op);

//register format : ps0 is a full double . ps1 has 24 bits of mantissa , the 11 bit exponent and the class of the value it
//was given (a nan stays a nan and a nonzero a nonzero when the 24 bits don't say so) , kept here as bit 0 set
#define FPU_S_LOW 0x1FFFFFFFull	//the mantissa bits a single doesn't have
INLINE u64 fpu_ps1(u64 v)
{
	u64 r = v & ~FPU_S_LOW;
	u64 a = v << 1;
	if (a != 0 && ((r << 1) == 0 || (a > 0xFFE0000000000000ull && (r << 1) == 0xFFE0000000000000ull)))
		r |= 1;
	return r;
}

//the denormal mark : a single denormal that came from lfs , psq_l or a single op . psq_st stores it as 0 , w/o the mark
//(lfd , double ops) it stores other values . ctx.fpden has a bit per register and lane , it only means something while
//the lane holds a value below 2^-126 : what writes such a value sets or clears it , the rest leaves it alone
INLINE bool fpu_isden(u64 v)
{
	return ((v >> 52) & 0x7FF) <= 896 && (v << 1) != 0;
}
INLINE void fpu_mark(u32 r, u32 lane, u32 on)
{
	u32& m = gc_ctx()->fpden[lane];
	m = (m & ~(1u << r)) | (on << r);
}
INLINE u32 fpu_marked(u32 r, u32 lane)
{
	return (gc_ctx()->fpden[lane] >> r) & 1;
}
//ps0 <- v by something that doesn't mark (lfd , double ops)
INLINE void fpu_unmark(u32 r, u64 v)
{
	if (fpu_isden(v))
		fpu_mark(r, 0, 0);
}

//a single's value and not a denormal : moves copy the bits , no marks
INLINE bool fpu_plain(u64 v)
{
	return (v & FPU_S_LOW) == 0 && !fpu_isden(v);
}

//psq_st of one lane , any value . the in range ones are done inline (psq_quant)
u32 fpu_quant(u64 v, u32 t, s32 scale, u32 mark);

//estimate tables : {base , slope} , value = base - slope * the next bits , only the top 15 fraction bits of b count
extern const u16 fpu_res_tab[32][2];
extern const u16 fpu_rsq_tab[32][2];

//1 / 1.f : 1.24 fixed point , bit 24 always set
INLINE u32 fpu_res_mant(u64 b)
{
	u32 k = (u32)(b >> 37) & 0x7FFF;
	const u16* t = fpu_res_tab[k >> 10];
	return ((u32)t[0] << 10) - t[1] * (k & 1023);
}
//1 / sqrt(b) of a normal positive b , as a double (26 bits of mantissa)
INLINE u64 fpu_rsq_norm(s32 e, u64 b)
{
	u32 k = (u32)(b >> 37) & 0x7FFF, odd = e & 1;
	const u16* t = fpu_rsq_tab[odd << 4 | k >> 11];
	u32 m = (((u32)t[0] << 11) - t[1] * (k & 2047)) << odd;
	return (u64)(0x3FE - ((e - 1023) >> 1)) << 52 | (u64)(m & 0x3FFFFFF) << 26;
}
