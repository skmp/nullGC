#pragma once
//shared by the cpu_ops_*.cpp opcode groups : fields , registers , memory , cr/xer/fpscr helpers
//group specific helpers go in the group's own header (cpu_ops_<group>.h)
#include "cpu_ops.h"
#include "regs.h"
#include "exceptions.h"
#include "mtag.h"
#include "gc/mem/mem.h"
#include <cfenv>

#define cpu_op(opname) void cpu_opcode_##opname(u32 op)
//the interpreter's guest block ends after this op (gekko_int.cpp)
#define blk_end() (gc_ctx()->ileft = 1)


//complex ehh ?
#define OPCODE_FIELD(bit, sz) ((op>>(31-(bit+sz-1))) & ((1<<sz)-1))

//opcode fields
#define ofA ( OPCODE_FIELD(11,5) )
#define ofC ( OPCODE_FIELD(21,5) )
#define ofB ( OPCODE_FIELD(16,5) )
#define ofD ( OPCODE_FIELD(6,5) )
#define ofS ofD
#define ofSIMM16 ( OPCODE_FIELD(16,16) )
#define ofUIMM16 ( OPCODE_FIELD(16,16) )

//faster way to get em ...
#define simm16 ((s16)op)
#define uimm16 ((u16)op)

#define ofBO ofD
#define ofBI ofA
#define ofBD (uimm16&0xFFFC)

#define ofcrfD ( OPCODE_FIELD(6,3) )
#define ofcrfS ( OPCODE_FIELD(11,3) )

#define ofcrbD ( OPCODE_FIELD(6,5) )
#define ofcrbA ( OPCODE_FIELD(11,5) )
#define ofcrbB ( OPCODE_FIELD(16,5) )

#define ofLI ( OPCODE_FIELD(6,24)<<2 )

#define ofRc ( OPCODE_FIELD(31,1) )
#define ofOE ( OPCODE_FIELD(21,1) )
#define ofME ( OPCODE_FIELD(26,5) )
#define ofMB ( OPCODE_FIELD(21,5) )
#define ofSH ( OPCODE_FIELD(16,5) )

#define ofLK ( OPCODE_FIELD(31,1) )
#define ofAA ( OPCODE_FIELD(30,1) )

#define d simm16

#define ra  (gpr[ofA])
#define ra0 (ofA==0?0:ra)
#define rb  (gpr[ofB])
#define rd  (gpr[ofD])
#define rs  (gpr[ofS])

#define rmem32u(to, rbase) to=ReadMem32((rbase))
#define rmem32ubi(to, rbase, s_offset) to=ReadMem32((rbase)+(s_offset))

#define rmem16u(to, rbase) to=ReadMem16((rbase))
#define rmem16ubi(to, rbase, s_offset) to=ReadMem16((rbase)+(s_offset))

#define rmem8u(to, rbase) to=ReadMem8((rbase))
#define rmem8ubi(to, rbase, s_offset) to=ReadMem8((rbase)+(s_offset))

#define wmem32u(rbase, data)			    WriteMem32(rbase,data)
#define wmem32ubi(rbase, s_offset, data) WriteMem32((rbase)+(s_offset),data)

#define wmem16u(rbase, data)			    WriteMem16(rbase,data)
#define wmem16ubi(rbase, s_offset, data) WriteMem16((rbase)+(s_offset),data)


#define wmem8u(rbase, data)			    WriteMem8(rbase,data)
#define wmem8ubi(rbase, s_offset, data) WriteMem8((rbase)+(s_offset),data)

//64 bit , lfd/stfd/psq later
#define rmem64u(to, rbase) to=ReadMem64((rbase))
#define wmem64u(rbase, data)			    WriteMem64(rbase,data)

#define sx(X, n)					((s32)((X) << (32 - (n))) >> (32 - (n)))
#define sx8(x)					((u32)(s32)(s8)(u8) x)
#define sx16(x)					((u32)(s32)(s16)(u16) x)

#define zx8(x)					((u32)(u8) x)
#define zx16(x)					((u32)(u16) x)

//invalid/unimplemented opcode , program exception (or halt , see cpu_invalid_op)
void i_nimp(const char* text, u32 op);

INLINE void cr_cr0(u32 x)
{
	if ((s32)x < 0)
		cr[0].bit0 = 1;
	else
		cr[0].bit0 = 0;

	if ((s32)x > 0)
		cr[0].bit1 = 1;
	else
		cr[0].bit1 = 0;

	if (x == 0)
		cr[0].bit2 = 1;
	else
		cr[0].bit2 = 0;

	cr[0].bit3 = xer.so;
}

//cr field b <- 4 bit value (lt gt eq so / fl fg fe fu)
INLINE void cr_set_field(u32 b, u32 v)
{
	cr_set_field_word(b, cr_unpack(v));
}
INLINE u32 cr_get_field(u32 b)
{
	return cr_pack(cr_field_word(b));
}

//fp , the raw bits of ps0/ps1 and f32/f64 values
INLINE u64 f64_bits(f64 v)
{
	u64 r;
	memcpy(&r, &v, 8);
	return r;
}
INLINE f64 bits_f64(u64 v)
{
	f64 r;
	memcpy(&r, &v, 8);
	return r;
}
INLINE u32 f32_bits(f32 v)
{
	u32 r;
	memcpy(&r, &v, 4);
	return r;
}
INLINE f32 bits_f32(u32 v)
{
	f32 r;
	memcpy(&r, &v, 4);
	return r;
}
//lfd/stfd/fctiw/mffs.. move ps0 as 64 bits
#define fpr_ps0_bits(r) f64_bits(fpr[r].ps0)
#define fpr_set_ps0_bits(r, v) (fpr[r].ps0 = bits_f64(v))
#define fpr_ps1_bits(r) f64_bits(fpr[r].ps1)
#define fpr_set_ps1_bits(r, v) (fpr[r].ps1 = bits_f64(v))

//single precision results , computed then rounded to f32 , kept as double (like the hw)
INLINE f64 ps_round_single(f64 v)
{
	return (f64)(f32)v;
}

//load single conversion (lfs , psq_l f32) , exact , snan stays snan , denormals normalize
INLINE u64 f32_to_f64_bits(u32 w)
{
	u64 s = (u64)(w & 0x80000000) << 32;
	u32 e = (w >> 23) & 0xFF;
	u64 f = w & 0x7FFFFF;
	if (e == 0xFF)
		return s | 0x7FF0000000000000ull | (f << 29);
	if (e)
		return s | ((u64)(e + 1023 - 127) << 52) | (f << 29);
	if (!f)
		return s;
	//denormal , normalize the fraction
	u32 x = 1023 - 126;
	while (!(f & 0x800000))
	{
		f <<= 1;
		x--;
	}
	return s | ((u64)x << 52) | ((f & 0x7FFFFF) << 29);
}
INLINE f64 f32_to_f64(u32 w)
{
	return bits_f64(f32_to_f64_bits(w));
}

INLINE bool f32_isden(u32 w)
{
	return (w & 0x7F800000) == 0 && (w << 1) != 0;
}

//store single conversion (stfs , psq_st f32) , no rounding , the bits are sliced
//exp 874..896 denormalizes (truncating) , below 874 the manual says undefined , hw slices too and gives a double denormal
//bit 23
INLINE u32 f64_bits_to_f32(u64 v)
{
	u32 e = (u32)(v >> 52) & 0x7FF;
	if (e >= 874 && e <= 896)
	{
		u64 m = (v & 0xFFFFFFFFFFFFFull) | (1ull << 52);
		m >>= (897 - e);
		return (u32)((v >> 32) & 0x80000000) | (u32)((m >> 29) & 0x7FFFFF);
	}
	return (u32)((v >> 32) & 0xC0000000) | (u32)((v >> 29) & 0x3FFFFFFF) | ((!e && (v << 1)) ? 0x800000 : 0);
}
INLINE u32 f64_to_f32_bits(f64 v)
{
	return f64_bits_to_f32(f64_bits(v));
}

//fpscr
//cr1 <- fpscr fx fex vx ox (rc=1 fp ops)
INLINE void cr_cr1()
{
	cr_set_field(1, fpscr >> 28);
}
//recompute the vx/fex summaries
INLINE void fpscr_update_summary()
{
	u32 f = fpscr & ~(FPSCR_VX | FPSCR_FEX);
	if (f & FPSCR_VX_ALL)
		f |= FPSCR_VX;
	//enable bits (ve oe ue ze xe , 24-28) line up w/ vx ox ux zx xx >> 22
	if (((f >> 22) & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE)) & f)
		f |= FPSCR_FEX;
	fpscr = f;
}
//set exception bits , fx when any goes 0 -> 1
INLINE void fpscr_raise(u32 bits)
{
	if (bits & ~fpscr & FPSCR_EXC_ALL)
		fpscr |= FPSCR_FX;
	fpscr |= bits;
	fpscr_update_summary();
}
//host rounding follows fpscr[rn]
INLINE void fpscr_sync_host()
{
	static const int rm[4] = { FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD };
	fesetround(rm[fpscr & FPSCR_RN]);
}
//mtfsf/mtfsfi/mtfsb* write through this (summaries + host rounding)
INLINE void fpscr_write(u32 v)
{
	fpscr = v & ~0x800u;//the reserved bit reads 0 (wii)
	fpscr_update_summary();
	fpscr_sync_host();
	mtag_update();
}
//4 bit compare result , fl fg fe fu
INLINE u32 fp_cmp_cc(f64 a, f64 b)
{
	if (a < b)
		return 8;
	if (a > b)
		return 4;
	if (a == b)
		return 2;
	return 1;
}
//fprf (c + fpcc) for a double result
INLINE u32 fp_fprf(f64 v)
{
	u64 b = f64_bits(v);
	bool neg = (b >> 63) != 0;
	u32 e = (u32)(b >> 52) & 0x7FF;
	u64 f = b & 0xFFFFFFFFFFFFFull;
	if (e == 0x7FF)
		return f ? 0x11 : (neg ? 0x9 : 0x5);
	if (e == 0)
		return f ? (neg ? 0x18 : 0x14) : (neg ? 0x12 : 0x2);
	return neg ? 0x8 : 0x4;
}
INLINE void fpscr_set_fprf(u32 fprf)
{
	fpscr = (fpscr & ~FPSCR_FPRF) | (fprf << 12);
}
