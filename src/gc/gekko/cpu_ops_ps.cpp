#include "cpu_ops_ps.h"

//paired singles
//each lane is a double , single ops compute in double and round to single when storing (fp_lane , cpu_ops_fp.h)
//the usual cases , single values in and normal results out , are done here on the host . doubles in ps0 , nans , tiny
//and huge results , xe .. go to fpu_op (fpu_hw.cpp) , both as a wii does them (docs/hw/FPU.md)
//fpscr : fr fi and the exception bits from both lanes , fprf from ps0 (ps_sum1 : ps1)
//lanes move as raw bits (u64) , only arithmetic goes through f64 (x87 would quiet snans)
//psq : memory order == register order , a pair is one access , ps0 in the high half

#define PS_SIGN 0x8000000000000000ull

//two lanes of kind k , n : negated (nmadd / nmsub) . all operands are singles (w/ that frC needs no rounding)
static INLINE void ps_arith(u32 op, u32 k, u32 n, u64 a0, u64 a1, u64 b0, u64 b1, u64 c0, u64 c1)
{
	const u32 f = fpscr;
	f64 v0, v1;
	u32 f0, f1;
	if (((a0 | a1 | b0 | b1 | c0 | c1) & FPU_S_LOW) || (f & FPSCR_XE) || !fp_lane(k, bits_f64(a0), bits_f64(b0), bits_f64(c0), f, &v0, &f0) || !fp_lane(k, bits_f64(a1), bits_f64(b1), bits_f64(c1), f, &v1, &f1))
	{
		fpu_op(op);
		return;
	}
	if (n)
		v0 = fp_neg(v0), v1 = fp_neg(v1);
	fp_lane_fpscr(f, f0 | f1, v0);
	fpr[ofD].ps0 = v0;
	fpr[ofD].ps1 = v1;
	if (ofRc)
		cr_cr1();
}

#define PS_ARITH(name, k, n)                                                                                             \
	cpu_op(name)                                                                                                         \
	{                                                                                                                    \
		if (ps_check())                                                                                                  \
			return;                                                                                                      \
		const bool ub = k != FK_MUL, uc = k != FK_ADD && k != FK_SUB && k != FK_DIV;                                     \
		ps_arith(op, k, n, ps0_raw(ofA), ps1_raw(ofA), ub ? ps0_raw(ofB) : 0, ub ? ps1_raw(ofB) : 0, uc ? ps0_raw(ofC) : 0, \
		         uc ? ps1_raw(ofC) : 0);                                                                                 \
	}

//moves , both lanes , no fpscr . single values that aren't denormals go as they are , ps0 of anything else is rounded (rn)
static INLINE void ps_move(u32 op, u64 r0, u64 r1)
{
	if (!fpu_plain(r0) || !fpu_plain(r1))
	{
		fpu_op(op);
		return;
	}
	ps_set_raw(ofD, r0, r1);
	if (ofRc)
		cr_cr1();
}

//sign ops on the raw bits
#define PS_SIGN_OP(name, expr)                          \
	cpu_op(name)                                        \
	{                                                   \
		if (ps_check())                                 \
			return;                                     \
		u64 b0 = ps0_raw(ofB), b1 = ps1_raw(ofB);       \
		ps_move(op, b0 expr, b1 expr);                  \
	}

//nans (the invalid bits) and what a ps1 can't show in its bits : fpu_op
static INLINE void ps_cmp(u32 op, u64 a, u64 b)
{
	u32 cc = fp_cmp_cc(bits_f64(a), bits_f64(b));
	if (cc == 1 || ((a | b) & 1))
	{
		fpu_op(op);
		return;
	}
	fpscr = (fpscr & ~FPSCR_FPCC) | (cc << 12);
	cr_set_field(ofcrfD, cc);
}

//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(ps_cmpu0)
{
	if (ps_check())
		return;
	ps_cmp(op, ps0_raw(ofA), ps0_raw(ofB));
}

//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(ps_cmpo0)
{
	if (ps_check())
		return;
	ps_cmp(op, ps0_raw(ofA), ps0_raw(ofB));
}

//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
cpu_op(ps_cmpu1)
{
	if (ps_check())
		return;
	ps_cmp(op, ps1_raw(ofA), ps1_raw(ofB));
}

//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
cpu_op(ps_cmpo1)
{
	if (ps_check())
		return;
	ps_cmp(op, ps1_raw(ofA), ps1_raw(ofB));
}

//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
//d0 = a0 + b1 , d1 = c1
cpu_op(ps_sum0)
{
	if (ps_check())
		return;
	const u32 f = fpscr;
	u64 a0 = ps0_raw(ofA), b1 = ps1_raw(ofB), c1 = ps1_raw(ofC);
	f64 v;
	u32 fl;
	if (((a0 | b1) & FPU_S_LOW) || !fpu_plain(c1) || (f & FPSCR_XE) || !fp_lane(FK_ADD, bits_f64(a0), bits_f64(b1), 0, f, &v, &fl))
	{
		fpu_op(op);
		return;
	}
	fp_lane_fpscr(f, fl, v);
	ps_set_raw(ofD, f64_bits(v), c1);
	if (ofRc)
		cr_cr1();
}

//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
//d0 = c0 , d1 = a0 + b1 , fprf is d1's
cpu_op(ps_sum1)
{
	if (ps_check())
		return;
	const u32 f = fpscr;
	u64 a0 = ps0_raw(ofA), b1 = ps1_raw(ofB), c0 = ps0_raw(ofC);
	f64 v;
	u32 fl;
	if (((a0 | b1) & FPU_S_LOW) || !fpu_plain(c0) || (f & FPSCR_XE) || !fp_lane(FK_ADD, bits_f64(a0), bits_f64(b1), 0, f, &v, &fl))
	{
		fpu_op(op);
		return;
	}
	fp_lane_fpscr(f, fl, v);
	ps_set_raw(ofD, c0, f64_bits(v));
	if (ofRc)
		cr_cr1();
}

//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
//both lanes * c0
cpu_op(ps_muls0)
{
	if (ps_check())
		return;
	u64 c = ps0_raw(ofC);
	ps_arith(op, FK_MUL, 0, ps0_raw(ofA), ps1_raw(ofA), 0, 0, c, c);
}

//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
cpu_op(ps_muls1)
{
	if (ps_check())
		return;
	u64 c = ps1_raw(ofC);
	ps_arith(op, FK_MUL, 0, ps0_raw(ofA), ps1_raw(ofA), 0, 0, c, c);
}

//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
cpu_op(ps_madds0)
{
	if (ps_check())
		return;
	u64 c = ps0_raw(ofC);
	ps_arith(op, FK_MADD, 0, ps0_raw(ofA), ps1_raw(ofA), ps0_raw(ofB), ps1_raw(ofB), c, c);
}

//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
cpu_op(ps_madds1)
{
	if (ps_check())
		return;
	u64 c = ps1_raw(ofC);
	ps_arith(op, FK_MADD, 0, ps0_raw(ofA), ps1_raw(ofA), ps0_raw(ofB), ps1_raw(ofB), c, c);
}

//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
PS_ARITH(ps_div, FK_DIV, 0)
//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
PS_ARITH(ps_sub, FK_SUB, 0)
//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
PS_ARITH(ps_add, FK_ADD, 0)
//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
PS_ARITH(ps_mul, FK_MUL, 0)
//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
PS_ARITH(ps_msub, FK_MSUB, 0)
//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
PS_ARITH(ps_madd, FK_MADD, 0)
//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
PS_ARITH(ps_nmsub, FK_MSUB, 1)
//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
PS_ARITH(ps_nmadd, FK_MADD, 1)

//ps_sel 0 0 0 1 0 0 D A B C 1 0 1 1 1 Rc
//a >= 0 (-0 too) ? c : b , nan -> b
cpu_op(ps_sel)
{
	if (ps_check())
		return;
	u64 r0 = fpr[ofA].ps0 >= 0 ? ps0_raw(ofC) : ps0_raw(ofB);
	u64 r1 = fpr[ofA].ps1 >= 0 ? ps1_raw(ofC) : ps1_raw(ofB);
	ps_move(op, r0, r1);
}

//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
//tables (fpu_hw.h) , fi : the hidden 25th bit of either lane
cpu_op(ps_res)
{
	if (ps_check())
		return;
	u64 b0 = ps0_raw(ofB), b1 = ps1_raw(ofB);
	u32 e0 = 2045 - ((u32)(b0 >> 52) & 0x7FF), e1 = 2045 - ((u32)(b1 >> 52) & 0x7FF);
	//normal results
	if (e0 - 0x381 > 0x47E - 0x381 || e1 - 0x381 > 0x47E - 0x381)
	{
		fpu_op(op);
		return;
	}
	u32 t0 = fpu_res_mant(b0), t1 = fpu_res_mant(b1);
	fpscr = (fpscr & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF)) | (((t0 | t1) & 1) ? FPSCR_FI : 0) | ((b0 >> 63) ? 0x8000 : 0x4000);
	ps_set_raw(ofD, (b0 & PS_SIGN) | (u64)e0 << 52 | (u64)((t0 >> 1) & 0x7FFFFF) << 29, (b1 & PS_SIGN) | (u64)e1 << 52 | (u64)((t1 >> 1) & 0x7FFFFF) << 29);
	if (ofRc)
		cr_cr1();
}

//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
//frsqrte cut to 24 bits
cpu_op(ps_rsqrte)
{
	if (ps_check())
		return;
	u64 b0 = ps0_raw(ofB), b1 = ps1_raw(ofB);
	u32 e0 = (u32)(b0 >> 52), e1 = (u32)(b1 >> 52);
	//positive , not past the singles
	if (e0 - 1 >= 1150 || e1 - 1 >= 1150)
	{
		fpu_op(op);
		return;
	}
	fpscr = (fpscr & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF)) | 0x4000;
	ps_set_raw(ofD, fpu_rsq_norm((s32)e0, b0) & ~FPU_S_LOW, fpu_rsq_norm((s32)e1, b1) & ~FPU_S_LOW);
	if (ofRc)
		cr_cr1();
}

//ps_neg 0 0 0 1 0 0 D 00000 B 0 0 0 0 1 0 1 0 0 0 Rc
PS_SIGN_OP(ps_neg, ^PS_SIGN)
//ps_mr 0 0 0 1 0 0 D 00000 B 0 0 0 1 0 0 1 0 0 0 Rc
PS_SIGN_OP(ps_mr, | 0)
//ps_nabs 0 0 0 1 0 0 D 00000 B 0 0 1 0 0 0 1 0 0 0 Rc
PS_SIGN_OP(ps_nabs, | PS_SIGN)
//ps_abs 0 0 0 1 0 0 D 00000 B 0 1 0 0 0 0 1 0 0 0 Rc
PS_SIGN_OP(ps_abs, &~PS_SIGN)

//merges copy the lanes as they are
//ps_merge00 0 0 0 1 0 0 D A B 1 0 0 0 0 1 0 0 0 0 Rc
cpu_op(ps_merge00)
{
	if (ps_check())
		return;
	ps_move(op, ps0_raw(ofA), ps0_raw(ofB));
}

//ps_merge01 0 0 0 1 0 0 D A B 1 0 0 0 1 1 0 0 0 0 Rc
cpu_op(ps_merge01)
{
	if (ps_check())
		return;
	ps_move(op, ps0_raw(ofA), ps1_raw(ofB));
}

//ps_merge10 0 0 0 1 0 0 D A B 1 0 0 1 0 1 0 0 0 0 Rc
cpu_op(ps_merge10)
{
	if (ps_check())
		return;
	ps_move(op, ps1_raw(ofA), ps0_raw(ofB));
}

//ps_merge11 0 0 0 1 0 0 D A B 1 0 0 1 1 1 0 0 0 0 Rc
cpu_op(ps_merge11)
{
	if (ps_check())
		return;
	ps_move(op, ps1_raw(ofA), ps1_raw(ofB));
}

//quantized load/store
//a pair is one access , ps0 is the high part (memory order == register order)
//false : unaligned float , the exception is taken
static INLINE bool psq_load(u32 op, u32 ea, u32 r, u32 w, u32 i)
{
	u32 g = GQR(i);
	u32 t = (g & GQR_LD_TYPE) >> GQR_LD_TYPE_SHIFT;
	u32 s = (g & GQR_LD_SCALE) >> GQR_LD_SCALE_SHIFT;
	const u32 n = psq_size(t);
	if (n == 4 && ls_align4(ea, op))
		return false;
	u32 v0, v1;
	switch (n)
	{
	case 1:
		if (w)
			v0 = ReadMem8(ea), v1 = 0;
		else
		{
			u32 v = ReadMem16(ea);
			v0 = v >> 8, v1 = v & 0xFF;
		}
		break;
	case 2:
		if (w)
			v0 = ReadMem16(ea), v1 = 0;
		else
		{
			u32 v = ReadMem32(ea);
			v0 = v >> 16, v1 = v & 0xFFFF;
		}
		break;
	default:
		if (w)
			v0 = ReadMem32(ea), v1 = 0;
		else
		{
			u64 v = ReadMem64(ea);
			v0 = (u32)(v >> 32), v1 = (u32)v;
		}
		break;
	}
	ps_set_raw(r, psq_dequant(v0, t, s), w ? 0x3FF0000000000000ull : psq_dequant(v1, t, s));
	if (n == 4)
	{
		if (f32_isden(v0))
			fpu_mark(r, 0, 1);
		if (f32_isden(v1))
			fpu_mark(r, 1, 1);
	}
	return true;
}

//stores go through WriteMem* , so the gather pipe (0xCC008000) gets the whole pair
static INLINE bool psq_store(u32 op, u32 ea, u32 r, u32 w, u32 i)
{
	u32 g = GQR(i);
	u32 t = g & GQR_ST_TYPE;
	u32 s = (g & GQR_ST_SCALE) >> GQR_ST_SCALE_SHIFT;
	const u32 n = psq_size(t);
	if (n == 4 && ls_align4(ea, op))
		return false;
	u32 q0 = psq_quant(ps0_raw(r), t, s, fpu_marked(r, 0));
	switch (n)
	{
	case 1:
		if (w)
			WriteMem8(ea, (u8)q0);
		else
			WriteMem16(ea, (u16)((q0 << 8) | psq_quant(ps1_raw(r), t, s, fpu_marked(r, 1))));
		break;
	case 2:
		if (w)
			WriteMem16(ea, (u16)q0);
		else
			WriteMem32(ea, (q0 << 16) | psq_quant(ps1_raw(r), t, s, fpu_marked(r, 1)));
		break;
	default:
		if (w)
			WriteMem32(ea, q0);
		else
			WriteMem64(ea, ((u64)q0 << 32) | psq_quant(ps1_raw(r), t, s, fpu_marked(r, 1)));
		break;
	}
	return true;
}

//d form : w bit 16 , i 17-19 , d12 20-31 ; x form : w bit 21 , i 22-24
#define psq_w OPCODE_FIELD(16, 1)
#define psq_i OPCODE_FIELD(17, 3)
#define psq_d ((u32)sx(op & 0xFFF, 12))
#define psqx_w OPCODE_FIELD(21, 1)
#define psqx_i OPCODE_FIELD(22, 3)

//psq_l 1 1 1 0 0 0 D A w i d12
cpu_op(psq_l)
{
	if (psq_check())
		return;
	psq_load(op, ra0 + psq_d, ofD, psq_w, psq_i);
}

//psq_lu 1 1 1 0 0 1 D A w i d12
//ra=0 is an invalid form , ra (r0) is used and updated
cpu_op(psq_lu)
{
	if (psq_check())
		return;
	u32 ea = ra + psq_d;
	if (psq_load(op, ea, ofD, psq_w, psq_i))
		ra = ea;
}

//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
cpu_op(psq_lx)
{
	if (ps_check())
		return;
	psq_load(op, ra0 + rb, ofD, psqx_w, psqx_i);
}

//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
cpu_op(psq_lux)
{
	if (ps_check())
		return;
	u32 ea = ra + rb;
	if (psq_load(op, ea, ofD, psqx_w, psqx_i))
		ra = ea;
}

//psq_st 1 1 1 1 0 0 S A w i d12
cpu_op(psq_st)
{
	if (psq_check())
		return;
	psq_store(op, ra0 + psq_d, ofS, psq_w, psq_i);
}

//psq_stu 1 1 1 1 0 1 S A w i d12
cpu_op(psq_stu)
{
	if (psq_check())
		return;
	u32 ea = ra + psq_d;
	if (psq_store(op, ea, ofS, psq_w, psq_i))
		ra = ea;
}

//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
cpu_op(psq_stx)
{
	if (ps_check())
		return;
	psq_store(op, ra0 + rb, ofS, psqx_w, psqx_i);
}

//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
cpu_op(psq_stux)
{
	if (ps_check())
		return;
	u32 ea = ra + rb;
	if (psq_store(op, ea, ofS, psqx_w, psqx_i))
		ra = ea;
}
