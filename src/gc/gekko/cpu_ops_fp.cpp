#include "cpu_ops_fp.h"
#include "fpu_hw.h"

//scalar fp
//double ops write ps0 , ps1 is kept
//moves (fmr fneg fabs fnabs fsel) copy bits , nan classification reads the register bits (x87 quiets snans)
//single ops (fadds .. fnmadds , frsp) compute , round to single , write ps0 , and ps1 : the same op on the operands cut
//to 24 bits (frC 25) , so the same value when they are singles
//the host does the usual cases here , the rest is fpu_op (fpu_hw.cpp) , both as a wii does them (docs/hw/FPU.md)

//the double result in round toward zero , inex : it was inexact
static FP_NOINLINE f64 fp_calc_rz(u32 k, f64 a, f64 b, f64 c, u32* inex)
{
	u32 sv = hfp_round_rz();
	hfp_clear();
	fp_dep(a);
	fp_dep(b);
	fp_dep(c);
	f64 r = fp_calc(k, a, b, c);
	fp_dep(r);
	*inex = hfp_flags() & HF_INEX;
	hfp_round_restore(sv);
	return r;
}

//rn = nearest , inexact double result v : was the magnitude rounded up ?
static FP_NOINLINE bool fp_up_nearest(u32 k, f64 a, f64 b, f64 c, f64 v)
{
	u32 inex;
	f64 rz = fp_calc_rz(k, a, b, c, &inex);
	return fp_abs(v) > fp_abs(rz);
}

//ps0 <- a double op's result
static INLINE void fp_store(u32 D, f64 v)
{
	fpr[D].ps0 = v;
	fpu_unmark(D, f64_bits(v));
}

//double madds (and mul/div where fma is slow) , fi from the host flags
//n negate the result (fnmadd/fnmsub , after rounding)
static INLINE void fp_arith(u32 op, u32 k, u32 n, f64 a, f64 b, f64 c)
{
	hfp_clear();
	fp_dep(a);
	fp_dep(b);
	fp_dep(c);
	f64 v = fp_calc(k, a, b, c);
	fp_dep(v);
	u32 fl = hfp_flags();

	u32 f = fpscr;
	u64 vb = f64_bits(v);
	u32 e = (u32)(vb >> 52) & 0x7FF;
	if ((fl & ~HF_INEX) || fp_isnan_b(vb) || (f & FPSCR_XE) || (e <= 1 && (fl || (vb << 1))))
	{
		fpu_op(op);
		return;
	}

	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (fl)
	{
		nf |= fp_inexact_bits(f, v, v);
		if (!(f & FPSCR_RN) && fp_up_nearest(k, a, b, c, v))
			nf |= FPSCR_FR;
		if (!(f & FPSCR_XX))
			nf |= FPSCR_FX;
	}
	if (n)
		v = fp_neg(v);
	fpscr = nf | (fp_fprf(v) << 12);
	fp_store(ofD, v);
	if (ofRc)
		cr_cr1();
}

//single results , c as it is in the register
static INLINE void fp_arith_s(u32 op, u32 k, u32 n, f64 a, f64 b, f64 c)
{
	const u32 f = fpscr;
	const bool uc = k == FK_MUL || k == FK_MADD || k == FK_MSUB;
	f64 v, v1;
	u32 fi, fi1;
	bool ok = fp_lane(k, a, b, uc ? fp_round_c(c) : c, f, &v, &fi) && !(f & FPSCR_XE);
	v1 = v;
	if (((f64_bits(a) | f64_bits(b) | f64_bits(c)) & FPU_S_LOW) && ok)
	{
		//double operands , ps1 differs
		if (k == FK_RSP)
			v1 = bits_f64(f64_bits(b) & ~FPU_S_LOW);
		else
			ok = !fp_dden(a) && !fp_dden(b) && !fp_dden(c) && fp_lane(k, bits_f64(f64_bits(a) & ~FPU_S_LOW), bits_f64(f64_bits(b) & ~FPU_S_LOW), bits_f64(f64_bits(c) & ~0xFFFFFFFull), f, &v1, &fi1);
	}
	if (!ok)
	{
		fpu_op(op);
		return;
	}
	if (n)
		v = fp_neg(v), v1 = fp_neg(v1);
	fp_lane_fpscr(f, fi, v);
	fpr[ofD].ps0 = v;
	fpr[ofD].ps1 = v1;
	if (ofRc)
		cr_cr1();
}

//double add/sub
static INLINE void fp_arith_dadd(u32 op, u32 k, f64 a, f64 b)
{
	f64 y = k == FK_SUB ? fp_neg(b) : b;
	f64 r = a + y;
	u64 rbt = f64_bits(r);
	u32 e = (u32)(rbt >> 52) & 0x7FF;
	u32 f = fpscr;
	if (!((e > 1 && e < 0x7FE) || !(rbt << 1)) || (f & FPSCR_XE))
	{
		fpu_op(op);
		return;
	}
	bool ab = fp_abs(a) >= fp_abs(y);
	f64 big = ab ? a : y;
	f64 small = ab ? y : a;
	//t : the exact error x - r in rn = nearest , != 0 iff inexact in every mode
	f64 t = small - (r - big);
	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (t != 0)
	{
		//rn = nearest : rounded up when the error has the other sign , else by the mode
		if (f & FPSCR_RN)
			nf |= fp_inexact_bits(f, r, r) | ((f & FPSCR_XX) ? 0 : FPSCR_FX);
		else
			nf |= FPSCR_FI | FPSCR_XX | ((f & FPSCR_XX) ? 0 : FPSCR_FX) | (((f64_bits(t) ^ rbt) >> 63) ? FPSCR_FR : 0);
	}
	nf |= fp_fprf(r) << 12;
	fpscr = nf;
	fp_store(ofD, r);
	if (ofRc)
		cr_cr1();
}

//double mul/div , the error from fma , where fma is hw (x86-64 glibc picks the fma3 one at runtime)
#if defined(__FP_FAST_FMA) || defined(__x86_64__)
#define FP_FMA_ERR 1
#endif

#ifdef FP_FMA_ERR
static INLINE void fp_arith_dmul(u32 op, u32 k, f64 a, f64 b, f64 c)
{
	f64 r = k == FK_MUL ? a * c : a / b;
	u64 rbt = f64_bits(r);
	u32 e = (u32)(rbt >> 52) & 0x7FF;
	u32 ea = (u32)(f64_bits(a) >> 52) & 0x7FF;
	u32 eo = (u32)(f64_bits(k == FK_MUL ? c : b) >> 52) & 0x7FF;
	u32 f = fpscr;
	//the error is exact when nothing is near the bottom of the range
	if (!(e > 107 && e < 0x7FE && ea > 107 && ea < 0x7FF && eo > 107 && eo < 0x7FF) ||
	    (f & FPSCR_XE))
	{
		fpu_op(op);
		return;
	}
	//mul : x - r = a*c - r , div : x - r = (a - r*b) / b
	f64 t = k == FK_MUL ? fma(a, c, fp_neg(r)) : fma(fp_neg(r), b, a);
	u64 tb = f64_bits(t) ^ (k == FK_MUL ? 0 : (f64_bits(b) & FP_SIGN));
	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (t != 0)
	{
		if (f & FPSCR_RN)
			nf |= fp_inexact_bits(f, r, r) | ((f & FPSCR_XX) ? 0 : FPSCR_FX);
		else
			nf |= FPSCR_FI | FPSCR_XX | ((f & FPSCR_XX) ? 0 : FPSCR_FX) | (((tb ^ rbt) >> 63) ? FPSCR_FR : 0);
	}
	nf |= fp_fprf(r) << 12;
	fpscr = nf;
	fp_store(ofD, r);
	if (ofRc)
		cr_cr1();
}
#else
#define fp_arith_dmul(op, k, a, b, c) fp_arith(op, k, 0, a, b, c)
#endif

#define FPA (fpr[ofA].ps0)
#define FPB (fpr[ofB].ps0)
#define FPC (fpr[ofC].ps0)

//fdivsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(fdivsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_DIV, 0, FPA, FPB, 0);
}

//fsubsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(fsubsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_SUB, 0, FPA, FPB, 0);
}

//faddsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
cpu_op(faddsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_ADD, 0, FPA, FPB, 0);
}

//fresx 1 1 1 0 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 0 0 Rc
//a table (fpu_hw.h) , fi is the hidden 25th bit , xx isn't touched
cpu_op(fresx)
{
	if (fp_check())
		return;
	u64 b = fp_rbits(ofB);
	s32 re = 2045 - (s32)((u32)(b >> 52) & 0x7FF);
	if (re < 0x381 || re > 0x47E)
	{
		fpu_op(op);
		return;
	}
	u32 t = fpu_res_mant(b);
	u64 v = (b & FP_SIGN) | (u64)(u32)re << 52 | (u64)((t >> 1) & 0x7FFFFF) << 29;
	fpscr = (fpscr & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF)) | ((t & 1) ? FPSCR_FI : 0) | ((b >> 63) ? 0x8000 : 0x4000);
	fpr[ofD].ps0 = fpr[ofD].ps1 = bits_f64(v);
	if (ofRc)
		cr_cr1();
}

//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
cpu_op(fmulsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MUL, 0, FPA, 0, FPC);
}

//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MSUB, 0, FPA, FPB, FPC);
}

//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MADD, 0, FPA, FPB, FPC);
}

//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MSUB, 1, FPA, FPB, FPC);
}

//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MADD, 1, FPA, FPB, FPC);
}

//ps0 <- v , S's bits w/ another sign , the denormal mark goes along (fpu_hw.h)
static INLINE void fp_move(u32 D, u64 v, u32 S)
{
	fp_wbits(D, v);
	if (fpu_isden(v))
		fpu_mark(D, 0, fpu_marked(S, 0));
}

//compares : crfD and fpcc <- fl fg fe fu , fcmpo also flags qnans (vxvc)
static INLINE void fp_cmp(u32 op, bool ordered)
{
	u64 ab = fp_rbits(ofA);
	u64 bb = fp_rbits(ofB);
	u32 cc;
	u32 exc = 0;
	if (fp_isnan_b(ab) || fp_isnan_b(bb))
	{
		cc = 1;
		if (fp_issnan_b(ab) || fp_issnan_b(bb))
		{
			exc = FPSCR_VXSNAN;
			if (ordered && !(fpscr & FPSCR_VE))
				exc |= FPSCR_VXVC;
		}
		else if (ordered)
			exc = FPSCR_VXVC;
	}
	else
		cc = fp_cmp_cc(bits_f64(ab), bits_f64(bb));
	cr_set_field(ofcrfD, cc);
	fpscr = (fpscr & ~FPSCR_FPCC) | (cc << 12);
	if (exc)
	{
		fpscr_raise(exc);
		fp_fe_check(exc);
	}
}

//fcmpu 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(fcmpu)
{
	if (fp_check())
		return;
	fp_cmp(op, false);
}

//frspx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 0 0 Rc
//a single op : ps1 is frB cut to 24 bits
cpu_op(frspx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_RSP, 0, 0, FPB, 0);
}

//fctiw/fctiwz : frD low word <- s32 , saturated , nan -> 0x80000000 (vxcvi)
//the high word is undefined in the manual , gekko returns 0xFFF80000 (| 1 for a zero result from a negative)
//fprf is not changed
static INLINE void fp_ctiw(u32 op, bool z)
{
	u32 D = ofD;
	u64 bb = fp_rbits(ofB);
	u32 old = fpscr;
	u32 f = old & ~(FPSCR_FI | FPSCR_FR);
	u32 exc = 0;
	u32 res;
	if (fp_isnan_b(bb))
	{
		res = 0x80000000;
		exc = FPSCR_VXCVI | (fp_issnan_b(bb) ? FPSCR_VXSNAN : 0);
	}
	else
	{
		//nearbyint follows the host rounding (= fpscr[rn])
		f64 b = bits_f64(bb);
		f64 i = z ? trunc(b) : nearbyint(b);
		if (i > 2147483647.0)
		{
			res = 0x7FFFFFFF;
			exc = FPSCR_VXCVI;
		}
		else if (i < -2147483648.0)
		{
			res = 0x80000000;
			exc = FPSCR_VXCVI;
		}
		else
		{
			res = (u32)(s32)i;
			if (i != b)
			{
				exc = FPSCR_XX;
				f |= FPSCR_FI;
				if (fp_abs(i) > fp_abs(b))
					f |= FPSCR_FR;
			}
		}
	}
	if (!((exc & FPSCR_VXCVI) && (old & FPSCR_VE)))
	{
		u64 hi = 0xFFF80000ull | ((res == 0 && (bb >> 63)) ? 1 : 0);
		fp_wbits(D, (hi << 32) | res);
	}
	fpscr = f;
	fpscr_raise(exc);
	if (ofRc)
		cr_cr1();
	fp_fe_check(exc);
}

//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
cpu_op(fctiwx)
{
	if (fp_check())
		return;
	fp_ctiw(op, false);
}

//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
cpu_op(fctiwzx)
{
	if (fp_check())
		return;
	fp_ctiw(op, true);
}

//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(fdivx)
{
	if (fp_check())
		return;
	fp_arith_dmul(op, FK_DIV, FPA, FPB, 0);
}

//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(fsubx)
{
	if (fp_check())
		return;
	fp_arith_dadd(op, FK_SUB, FPA, FPB);
}

//faddx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
cpu_op(faddx)
{
	if (fp_check())
		return;
	fp_arith_dadd(op, FK_ADD, FPA, FPB);
}

//fselx 1 1 1 1 1 1 D A B C 1 0 1 1 1 Rc
//frD <- frA >= 0 ? frC : frB (nan frA -> frB , -0 >= 0) , no fpscr change
cpu_op(fselx)
{
	if (fp_check())
		return;
	u32 S = FPA >= 0.0 ? ofC : ofB;
	fp_move(ofD, fp_rbits(S), S);
	if (ofRc)
		cr_cr1();
}

//fmulx 1 1 1 1 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
cpu_op(fmulx)
{
	if (fp_check())
		return;
	fp_arith_dmul(op, FK_MUL, FPA, 0, FPC);
}

//frsqrtex 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 1 0 Rc
//a table (fpu_hw.h) , 26 bits of mantissa , ps1 is kept
cpu_op(frsqrtex)
{
	if (fp_check())
		return;
	u64 b = fp_rbits(ofB);
	u32 e = (u32)(b >> 52);
	if (e - 1 >= 1150)
	{
		//0 , denormal , negative , inf , nan , past the singles (the result can be one that touches the marks)
		fpu_op(op);
		return;
	}
	fpscr = (fpscr & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF)) | 0x4000;
	fpr[ofD].ps0 = bits_f64(fpu_rsq_norm((s32)e, b));
	if (ofRc)
		cr_cr1();
}

//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MSUB, 0, FPA, FPB, FPC);
}

//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MADD, 0, FPA, FPB, FPC);
}

//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MSUB, 1, FPA, FPB, FPC);
}

//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MADD, 1, FPA, FPB, FPC);
}

//fcmpo 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(fcmpo)
{
	if (fp_check())
		return;
	fp_cmp(op, true);
}

//mtfs* write fpscr directly (fx too) , fex/vx are summaries and can't be set
//a write that turns fex on w/ msr[fe0|fe1] takes the program exception
static INLINE void fp_mtfs(u32 op, u32 v)
{
	u32 old = fpscr;
	fpscr_write(v);
	if (ofRc)
		cr_cr1();
	if ((fpscr & ~old & FPSCR_FEX) && (msr & (MSR_FE0 | MSR_FE1)))
		exc_program(SRR1_PROG_FPE);
}

//mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
//setting an exception bit 0 -> 1 sets fx too
cpu_op(mtfsb1x)
{
	if (fp_check())
		return;
	u32 m = 0x80000000 >> ofcrbD;
	u32 v = fpscr | m;
	if (m & FPSCR_EXC_ALL & ~fpscr)
		v |= FPSCR_FX;
	fp_mtfs(op, v);
}

//fnegx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 1 0 1 0 0 0 Rc
cpu_op(fnegx)
{
	if (fp_check())
		return;
	fp_move(ofD, fp_rbits(ofB) ^ FP_SIGN, ofB);
	if (ofRc)
		cr_cr1();
}

//mcrfs 1 1 1 1 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0
//crfD <- fpscr field crfS , the exception bits copied are cleared (not fex/vx)
cpu_op(mcrfs)
{
	if (fp_check())
		return;
	u32 sh = 28 - 4 * ofcrfS;
	cr_set_field(ofcrfD, (fpscr >> sh) & 0xF);
	fpscr &= ~((0xFu << sh) & (FPSCR_FX | FPSCR_EXC_ALL));
	fpscr_update_summary();
}

//mtfsb0x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 Rc
cpu_op(mtfsb0x)
{
	if (fp_check())
		return;
	fp_mtfs(op, fpscr & ~(0x80000000 >> ofcrbD));
}

//fmrx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 1 0 0 1 0 0 0 Rc
cpu_op(fmrx)
{
	if (fp_check())
		return;
	fp_move(ofD, fp_rbits(ofB), ofB);
	if (ofRc)
		cr_cr1();
}

//mtfsfix 1 1 1 1 1 1 crfD 0 0 0 0 0 0 0 IMM 0 0 0 1 0 0 0 0 1 1 0 Rc
cpu_op(mtfsfix)
{
	if (fp_check())
		return;
	u32 sh = 28 - 4 * ofcrfD;
	u32 imm = OPCODE_FIELD(16, 4);
	fp_mtfs(op, (fpscr & ~(0xFu << sh)) | (imm << sh));
}

//fnabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 1 0 0 0 1 0 0 0 Rc
cpu_op(fnabsx)
{
	if (fp_check())
		return;
	fp_move(ofD, fp_rbits(ofB) | FP_SIGN, ofB);
	if (ofRc)
		cr_cr1();
}

//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
cpu_op(fabsx)
{
	if (fp_check())
		return;
	fp_move(ofD, fp_rbits(ofB) & ~FP_SIGN, ofB);
	if (ofRc)
		cr_cr1();
}

//mffsx 1 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 0 1 1 1 Rc
//frD low word <- fpscr , high word undefined in the manual , 0xFFF80000 like fctiw
cpu_op(mffsx)
{
	if (fp_check())
		return;
	fp_wbits(ofD, 0xFFF8000000000000ull | fpscr);
	if (ofRc)
		cr_cr1();
}

//mtfsfx 1 1 1 1 1 1 0 FM 0 B 1 0 1 1 0 0 0 1 1 1 Rc
//fields w/ their FM bit set <- frB low word
cpu_op(mtfsfx)
{
	if (fp_check())
		return;
	u32 fm = OPCODE_FIELD(7, 8);
	u32 m = 0;
	for (u32 i = 0; i < 8; i++)
		if (fm & (0x80 >> i))
			m |= 0xF0000000u >> (4 * i);
	fp_mtfs(op, (fpscr & ~m) | ((u32)fp_rbits(ofB) & m));
}
