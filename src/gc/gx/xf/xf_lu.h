#pragma once
#include "types.h"
#include "xf_fp.h"

//the xf's second float unit , 12 bit mantissas (docs/hw/GX_RASTER.md , measured on a wii) : normal matrix , light
//direction , lighting , the dot product of emboss . the rules of xf_fp.h :
//  inputs are cut toward 0 to 12 bits (xl_cut)
//  mul : the product cut toward 0 ; 0 times anything is 0 , a nan counts as 0
//  add : both operands cut toward 0 to 2 bits below the larger one's ulp , added , cut toward 0
//  1/x , 1/sqrt(x) : plain tables by the top 11 mantissa bits (1/sqrt : + the exponent's low bit) , 12 bit results , no
//    newton step , never above the true value : 1 -> 4095/4096
//the f32 ops below are exact (24 bit products , 15 bit sums) , the cuts are integer ops
//1/0 acts as a huge value (measured as a light's denominator) : inf here . not measured , our choice : results under
//2^-126 are 0 , over the f32 range inf
extern const u32 xl_rcp_tab[256], xl_rsq_tab[256];//pieces of 8 / 16 entries , base << 6 | slope

static INLINE f32 xl_cut(f32 v)
{
	u32 b = xf_bits(v);
	return xf_f32(b & 0x7F800000 ? b & 0xFFFFF000 : b & 0x80000000);
}
static INLINE f32 xl_mul(f32 a, f32 b)
{
	//0 * inf is the only nan that gets here (+ 0 : no -0)
	f32 p = a * b + 0.0f;
	return xl_cut(p == p ? p : 0);
}
static INLINE f32 xl_add(f32 a, f32 b)
{
	u32 x = xf_bits(a), y = xf_bits(b);
	s32 d = (s32)(x >> 23 & 0xFF) - (s32)(y >> 23 & 0xFF);
	u32 h = d >= 0 ? x : y, l = d >= 0 ? y : x;
	d = d >= 0 ? d : -d;
	return xl_cut(xf_f32(h) + xf_f32(d > 13 ? 0 : l & ~0u << (10 + d)));
}
static INLINE f32 xl_rcp(f32 x)
{
	u32 b = xf_bits(x), s = b & 0x80000000, e = b >> 23 & 0xFF, t = xl_rcp_tab[b >> 15 & 0xFF];
	if (!e)
		return xf_f32(s | 0x7F800000);
	if (e > 252)
		return xf_f32(s);
	return xf_f32(s | (253 - e) << 23 | (((t >> 6) - (t & 63) * (b >> 12 & 7)) >> 5 & 0x7FF) << 12);
}
//x >= 0 , 0 : 0 (only ever times 0)
static INLINE f32 xl_rsq(f32 x)
{
	u32 b = xf_bits(x) & 0x7FFFFFFF, e = b >> 23, o = ~e & 1, t = xl_rsq_tab[o << 7 | (b >> 16 & 0x7F)];
	if (!e)
		return 0;
	return xf_f32((189 - ((e - o) >> 1)) << 23 | (((t >> 6) - (t & 63) * (b >> 12 & 15)) >> 6 & 0x7FF) << 12);
}
//x x' + y y' first
static INLINE f32 xl_dot(const f32* a, const f32* b)
{
	return xl_add(xl_add(xl_mul(a[0], b[0]), xl_mul(a[1], b[1])), xl_mul(a[2], b[2]));
}
