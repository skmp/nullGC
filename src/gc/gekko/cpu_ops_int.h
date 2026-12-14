#pragma once
//integer arith/logic/rotate/shift/compare/trap (cpu_ops_int.cpp)
#include "cpu_ops_common.h"

//cr field b <- lt gt eq , so from xer
INLINE void cr_cmp(u32 b, bool lt, bool gt)
{
	cr[b].bit0 = lt;
	cr[b].bit1 = gt;
	cr[b].bit2 = !lt && !gt;
	cr[b].bit3 = xer.so;
}

INLINE void cr_uint(u32 x, u32 y, u32 b)
{
	cr_cmp(b, x<y, x> y);
}

INLINE void cr_sint(s32 x, s32 y, u32 b)
{
	cr_cmp(b, x<y, x> y);
}

//oe=1 forms , ov <- v , so is sticky
INLINE void xer_ov(u32 v)
{
	xer.ov = (u8)v;
	xer.so |= (u8)v;
}

//signed overflow of r = a + b (+ carry in) , both operands same sign and r differs
INLINE u32 ov_add(u32 a, u32 b, u32 r)
{
	return ((a ^ r) & (b ^ r)) >> 31;
}

//r = a + b + c , xer[ca] <- carry out , c is 0/1
//subf forms are ~a + b + 1 , so they go through here too
INLINE u32 add_ca(u32 a, u32 b, u32 c)
{
	u64 r = (u64)a + b + c;
	xer.ca = (u8)(r >> 32);
	return (u32)r;
}

extern u32 RotMask[32][32];
//y = 0..31 , masked so y=0 is not a shift by 32 , compilers emit a rotate
INLINE u32 rotl(u32 x, u32 y)
{
	return (x << (y & 31)) | (x >> ((32 - y) & 31));
}

INLINE u32 cntlz32(u32 x)
{
	return x ? (u32)__builtin_clz(x) : 32;
}

//tw/twi to field : 16 lt , 8 gt , 4 eq , 2 lt unsigned , 1 gt unsigned
INLINE bool trap_cond(u32 to, u32 a, u32 b)
{
	return ((to & 16) && (s32)a < (s32)b) || ((to & 8) && (s32)a > (s32)b) || ((to & 4) && a == b) || ((to & 2) && a < b) || ((to & 1) && a > b);
}
