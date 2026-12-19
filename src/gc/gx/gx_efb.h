#pragma once
#include "types.h"

//the efb's own memory as the pixel formats use it (measured on a wii , docs/hw/GX_PIXEL.md "EFB formats") , shared
//by the renderers (sw , webgpu's c side , the fpga model)
//
//the efb is 640 x 528 words of 24 bits , color and z apart . formats 0 1 (rgb8 / rgba6 , z24) : pixel (x , y) is word
//(x , y) . format 2 (rgb565_z16) : 640 x 264 pixels of 3 samples , 16 bits each (565 color , 16 bit z) , pixel (x , y)
//in the 2 words at row 2 (y & ~1) + 2 (x >> 5 & 1) + (x & 1) , columns 64 (x >> 6) + 4 ((x & 31) >> 1) +
//2 ((y ^ x >> 5) & 1) and the next :
//  even word = s1[7:0] << 16 | s0 , odd word = s2 << 8 | s1[15:8]
//the same layout w/ and w/o multisampling (w/o it a draw writes all 3 samples)

#define GX_F2_H 264

//the even word of format 2 pixel (x , y) , y < GX_F2_H
static INLINE u32 gx_f2_idx(u32 x, u32 y)
{
	u32 r = 2 * (y & ~1u) + 2 * ((x >> 5) & 1) + (x & 1);
	u32 c = 64 * (x >> 6) + 4 * ((x & 31) >> 1) + 2 * ((y ^ (x >> 5)) & 1);
	return r * 640 + c;
}
static INLINE void gx_f2_get(const u32* w, u32 s[3])
{
	s[0] = w[0] & 0xFFFF;
	s[1] = ((w[0] >> 16) & 0xFF) | (w[1] & 0xFF) << 8;
	s[2] = (w[1] >> 8) & 0xFFFF;
}
static INLINE void gx_f2_set(u32* w, const u32 s[3])
{
	w[0] = (s[1] & 0xFF) << 16 | (s[0] & 0xFFFF);
	w[1] = (s[2] & 0xFFFF) << 8 | ((s[1] >> 8) & 0xFF);
}

//the 16 bit z a format 2 sample stores of z (24 bits) , BP_PE_CTRL bits 3-5 zf ; compares run on it . formats 1-3 :
//e = min(leading 1s of z , emax) , u = e << (16 - eb) | (z >> max(base - min(e , emax - 1) , 0)) & the mantissa
//(eb , emax , base) = (2 , 3 , 9) (3 , 7 , 10) (4 , 12 , 11) ; 0 : z >> 8 ; 4-7 : ~(0-3) , the compare order inverted
static INLINE u32 gx_zcomp(u32 zf, u32 z)
{
	static const u8 t[4][3] = { { 0, 0, 8 }, { 2, 3, 9 }, { 3, 7, 10 }, { 4, 12, 11 } };
	z &= 0xFFFFFF;
	const u8* f = t[zf & 3];
	u32 u;
	if (!f[0])
		u = z >> 8;
	else
	{
		u32 n = (u32)__builtin_clz(~(z << 8) | 0xFF);
		u32 e = n < f[1] ? n : f[1], m = 16 - f[0];
		s32 sh = (s32)f[2] - (s32)(e < f[1] - 1u ? e : f[1] - 1u);
		u = e << m | ((z >> (sh > 0 ? sh : 0)) & ((1u << m) - 1));
	}
	return zf & 4 ? ~u & 0xFFFF : u;
}
