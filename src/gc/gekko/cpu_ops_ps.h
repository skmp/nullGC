#pragma once
//paired singles ps_* and quantized psq_* (cpu_ops_ps.cpp) , GQR(n) is in spr.h
#include "cpu_ops_common.h"
#include "cpu_ops_fp.h"
#include "cpu_ops_ls.h"
#include "fpu_hw.h"
#include "spr.h"
#include "bits.h"
#include <cmath>

//gating : hid2[pse]=0 -> illegal instruction (program) , then msr[fp]=0 -> fp unavailable
//the illegal check goes first , it is a decode time exception
INLINE bool ps_check()
{
	if (!(HID2 & HID2_PSE))
	{
		exc_program(SRR1_PROG_ILL);
		return true;
	}
	return fp_check();
}
//psq_l/lu/st/stu (non indexed) also need hid2[lsqe]
INLINE bool psq_check()
{
	if ((HID2 & (HID2_PSE | HID2_LSQE)) != (HID2_PSE | HID2_LSQE))
	{
		exc_program(SRR1_PROG_ILL);
		return true;
	}
	return fp_check();
}

//2^k , -64 < k < 64 , built from the bits (exact , no ldexp)
INLINE f64 ps_pow2(s32 k)
{
	return bits_f64((u64)(1023 + k) << 52);
}
//6 bit signed gqr scale
INLINE s32 gqr_scale(u32 s)
{
	return sx(s & 0x3F, 6);
}

//element size in bytes , types 1-3 are reserved , they act as f32 (hw)
INLINE u32 psq_size(u32 t)
{
	return (t & 4) ? ((t & 1) ? 2 : 1) : 4;
}

//raw lane bits , straight from/to the context (an f64 temp on x87 quiets snans)
INLINE u64 ps0_raw(u32 r)
{
	u64 v;
	memcpy(&v, &fpr[r].ps0, 8);
	return v;
}
INLINE u64 ps1_raw(u32 r)
{
	u64 v;
	memcpy(&v, &fpr[r].ps1, 8);
	return v;
}
INLINE void ps_set_raw(u32 r, u64 v0, u64 v1)
{
	memcpy(&fpr[r].ps0, &v0, 8);
	memcpy(&fpr[r].ps1, &v1, 8);
}

//load dequantize , raw element (zero extended) -> double bits
//f32 : exact conversion , scale ignored ; ints : value * 2^-scale (always exact in single)
INLINE u64 psq_dequant(u32 v, u32 t, u32 s)
{
	f64 r;
	switch (t)
	{
	case GQR_T_U8:
		r = (f64)(u8)v;
		break;
	case GQR_T_U16:
		r = (f64)(u16)v;
		break;
	case GQR_T_S8:
		r = (f64)(s8)v;
		break;
	case GQR_T_S16:
		r = (f64)(s16)v;
		break;
	default:
		return f32_to_f64_bits(v);
	}
	return f64_bits(r * ps_pow2(-gqr_scale(s)));
}

//store quantize , double bits -> raw element (low bits)
//f32 : the stfs conversion , scale ignored ; ints : value * 2^scale , saturated , rounded toward zero
//mark : fpu_marked of the lane . values out of a single's normal range (nan , inf too) are fpu_quant's
INLINE u32 psq_quant(u64 v, u32 t, u32 s, u32 mark)
{
	u32 e = (u32)(v >> 52) & 0x7FF;
	if (!(v << 1))
		return (t & 4) ? 0 : (u32)(v >> 32);
	if (e <= 896 || e > 1150)
		return fpu_quant(v, t, gqr_scale(s), mark);
	s32 lo, hi;
	switch (t)
	{
	case GQR_T_U8:
		lo = 0, hi = 255;
		break;
	case GQR_T_U16:
		lo = 0, hi = 65535;
		break;
	case GQR_T_S8:
		lo = -128, hi = 127;
		break;
	case GQR_T_S16:
		lo = -32768, hi = 32767;
		break;
	default:
		return f64_bits_to_f32(v);
	}
	f64 x = bits_f64(v) * ps_pow2(gqr_scale(s));
	s32 r = x >= hi ? hi : x <= lo ? lo
	                               : (s32)x;
	return (u32)r & ((t & 1) ? 0xFFFF : 0xFF);
}
