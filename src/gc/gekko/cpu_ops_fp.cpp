#include "cpu_ops_fp.h"

//scalar fp
//double ops write ps0 , ps1 is kept (the manual leaves it undefined)
//moves (fmr fneg fabs fnabs fsel) copy bits , nan classification reads the register bits (x87 quiets snans)
//single ops (fadds .. fnmadds , frsp , fres) compute , round to single , write ps0 and ps1 = ps0
//fpscr : fprf , fr/fi , fx + the sticky exception bits , vx/fex summaries , rn honoured (host rounding)
//enabled exceptions (ve/ze) leave frD and fprf alone , msr[fe0|fe1] then takes a program exception
//oe/ue exponent adjusted results are not modeled (the ieee default result is written)
//ni : tiny results flush to a signed zero , operands are used as is

static INLINE f64 fp_calc(u32 k, f64 a, f64 b, f64 c)
{
	switch (k)
	{
	case FK_ADD:
		return a + b;
	case FK_SUB:
		return a - b;
	case FK_MUL:
		return a * c;
	case FK_DIV:
		return a / b;
	case FK_MADD:
		return fp_fmadd(a, c, b);
	case FK_MSUB:
		return fp_fmadd(a, c, fp_neg(b));
	default:
		return b;
	}
}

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

//v != the exact result -> fi/xx (fx) , |v| > |exact| -> fr (rz is the exact one truncated , v is a double)
u32 fp_s_inexact_slow(u32 k, f64 a, f64 b, f64 c, f64 v)
{
	u32 inex;
	f64 rz = fp_calc_rz(k, a, b, c, &inex);
	if (!inex && v == rz)
		return 0;
	u32 nf = FPSCR_FI | FPSCR_XX;
	if (!(fpscr & FPSCR_XX))
		nf |= FPSCR_FX;
	if (fp_abs(v) > fp_abs(rz))
		nf |= FPSCR_FR;
	return nf;
}

//rn = nearest , inexact double result v : was the magnitude rounded up ?
static FP_NOINLINE bool fp_up_nearest(u32 k, f64 a, f64 b, f64 c, f64 v)
{
	u32 inex;
	f64 rz = fp_calc_rz(k, a, b, c, &inex);
	return fp_abs(v) > fp_abs(rz);
}

//invalid operation bits (vxsnan vxisi vxidi vxzdz vximz) for the operands
static u32 fp_vx(u32 k, u64 a, u64 b, u64 c)
{
	u32 vx = 0;
	bool na = FK_USES_A(k) && fp_isnan_b(a);
	bool nb = FK_USES_B(k) && fp_isnan_b(b);
	bool nc = FK_USES_C(k) && fp_isnan_b(c);
	if ((na && fp_issnan_b(a)) || (nb && fp_issnan_b(b)) || (nc && fp_issnan_b(c)))
		vx |= FPSCR_VXSNAN;
	bool imz = (fp_isinf_b(a) && fp_iszero_b(c)) || (fp_iszero_b(a) && fp_isinf_b(c));
	switch (k)
	{
	case FK_ADD:
	case FK_SUB:
		if (!na && !nb && fp_isinf_b(a) && fp_isinf_b(b) && (((a ^ b) >> 63) != 0) == (k == FK_ADD))
			vx |= FPSCR_VXISI;
		break;
	case FK_MUL:
		if (!na && !nc && imz)
			vx |= FPSCR_VXIMZ;
		break;
	case FK_DIV:
		if (!na && !nb && fp_isinf_b(a) && fp_isinf_b(b))
			vx |= FPSCR_VXIDI;
		if (!na && !nb && fp_iszero_b(a) && fp_iszero_b(b))
			vx |= FPSCR_VXZDZ;
		break;
	case FK_MADD:
	case FK_MSUB:
		if (na || nc)
			break;
		//inf * 0 is invalid even w/ a nan frB
		if (imz)
			vx |= FPSCR_VXIMZ;
		else if (!nb && (fp_isinf_b(a) || fp_isinf_b(c)) && fp_isinf_b(b) && (((a ^ b ^ c) >> 63) != 0) == (k == FK_MADD))
			vx |= FPSCR_VXISI;
		break;
	}
	return vx;
}

//frD <- v , single results go to ps1 too
static INLINE void fp_store(u32 D, u32 s, f64 v)
{
	fpr[D].ps0 = v;
	if (s)
		fpr[D].ps1 = v;
}

//nans , invalid ops , /0 , tiny results , enabled exceptions , ni , and exact fr/ux/rounding for singles
static FP_NOINLINE void fp_arith_slow(u32 op, u32 k, u32 s, u32 n, f64 a, f64 b, f64 c)
{
	u32 D = ofD;
	u32 old = fpscr;
	u32 f = old & ~(FPSCR_FI | FPSCR_FR);
	u32 exc = 0;
	//classify from the register bits , not a,b,c (an x87 load quiets snans)
	u64 ab = FK_USES_A(k) ? fp_rbits(ofA) : 0;
	u64 bb = FK_USES_B(k) ? fp_rbits(ofB) : 0;
	u64 cb = FK_USES_C(k) ? fp_rbits(ofC) : 0;
	f64 v;

	u32 vx = fp_vx(k, ab, bb, cb);
	bool na = FK_USES_A(k) && fp_isnan_b(ab);
	bool nb = FK_USES_B(k) && fp_isnan_b(bb);
	bool nc = FK_USES_C(k) && fp_isnan_b(cb);
	if (vx || na || nb || nc)
	{
		exc = vx;
		if (!(vx && (old & FPSCR_VE)))
		{
			//nan propagation a , b , c , else the default qnan , the sign is never flipped
			u64 r = na ? ab : nb   ? bb
			                  : nc ? cb
			                       : FP_DNAN;
			v = bits_f64(fp_qnan_b(r, s));
			f = (f & ~FPSCR_FPRF) | (0x11 << 12);
			fp_store(D, s, v);
		}
	}
	else if (k == FK_DIV && fp_iszero_b(bb) && !fp_isinf_b(ab))
	{
		exc = FPSCR_ZX;
		if (!(old & FPSCR_ZE))
		{
			v = bits_f64(((ab ^ bb) & FP_SIGN) | FP_EXP);
			f = (f & ~FPSCR_FPRF) | (fp_fprf(v) << 12);
			fp_store(D, s, v);
		}
	}
	else
	{
		u32 inex;
		f64 rz = fp_calc_rz(k, a, b, c, &inex);
		u32 cfl;
		bool up, tiny;
		if (s)
		{
			//round to odd in double , then one rounding to single (rn) is exact
			f64 ro = bits_f64(f64_bits(rz) | (inex ? 1 : 0));
			hfp_clear();
			fp_dep(ro);
			v = ps_round_single(ro);
			fp_dep(v);
			cfl = hfp_flags();
			inex |= cfl & HF_INEX;
			up = inex && fp_abs(v) > fp_abs(ro);
			tiny = fp_abs(rz) < 0x1p-126 && (f64_bits(rz) << 1 || inex);
		}
		else
		{
			hfp_clear();
			fp_dep(a);
			fp_dep(b);
			fp_dep(c);
			v = fp_calc(k, a, b, c);
			fp_dep(v);
			cfl = hfp_flags();
			up = inex && fp_abs(v) > fp_abs(rz);
			tiny = fp_abs(rz) < 0x1p-1022 && (f64_bits(rz) << 1 || inex);
		}
		if (cfl & HF_OVF)
			exc |= FPSCR_OX;
		//tininess before rounding , ue=0 : only when inexact
		if (tiny && (inex || (old & FPSCR_UE)))
			exc |= FPSCR_UX;
		if (inex)
		{
			exc |= FPSCR_XX;
			f |= FPSCR_FI;
			if (up)
				f |= FPSCR_FR;
		}
		if (old & FPSCR_NI)
		{
			u64 vb = f64_bits(v);
			u32 e = (u32)(vb >> 52) & 0x7FF;
			if (e < (s ? FP_S_EMIN : 1))
				v = bits_f64(vb & FP_SIGN);
		}
		if (n)
			v = fp_neg(v);
		f = (f & ~FPSCR_FPRF) | ((s ? fp_fprf_s(v) : fp_fprf(v)) << 12);
		fp_store(D, s, v);
	}
	fpscr = f;
	fpscr_raise(exc);
	if (ofRc)
		cr_cr1();
	fp_fe_check(exc);
}

//the common case inline : no nan/invalid/zx/ox/ux , no enables/ni , normal results
//k kind , s single , n negate the result (fnmadd/fnmsub , after rounding)
static INLINE void fp_arith(u32 op, u32 k, u32 s, u32 n, f64 a, f64 b, f64 c)
{
	hfp_clear();
	fp_dep(a);
	fp_dep(b);
	fp_dep(c);
	f64 r = fp_calc(k, a, b, c);
	f64 v = r;
	if (s)
	{
		fp_dep(r);
		v = ps_round_single(r);
	}
	fp_dep(v);
	u32 fl = hfp_flags();

	u32 f = fpscr;
	u64 vb = f64_bits(v);
	u32 e = (u32)(vb >> 52) & 0x7FF;
	bool slow = (fl & ~HF_INEX) || fp_isnan_b(vb) || (f & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE | FPSCR_NI));
	if (s)
	{
		//f32 tiny/denormal range , or double rounding can't be ruled out (single exact but double inexact , halfway tail)
		slow = slow || (e <= FP_S_EMIN && (fl || (vb << 1))) || (fl && (r == v || (f64_bits(r) & 0x1FFFFFFF) == 0x10000000));
	}
	else
		slow = slow || (e <= 1 && fl);
	if (slow)
	{
		fp_arith_slow(op, k, s, n, a, b, c);
		return;
	}

	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (fl)
	{
		nf |= FPSCR_FI | FPSCR_XX;
		if (!(f & FPSCR_XX))
			nf |= FPSCR_FX;
		bool up;
		switch (f & FPSCR_RN)
		{
		case 0:
			up = s ? fp_abs(v) > fp_abs(r) : fp_up_nearest(k, a, b, c, v);
			break;
		case 1:
			up = false;
			break;
		case 2:
			up = v > 0;
			break;
		default:
			up = v < 0;
			break;
		}
		if (up)
			nf |= FPSCR_FR;
	}
	if (n)
		v = fp_neg(v);
	nf |= fp_fprf(v) << 12;
	fpscr = nf;
	fp_store(ofD, s, v);
	if (ofRc)
		cr_cr1();
}

//flag free fast paths , host flag access (mxcsr/fpscr) is slow on most hosts
//inexact is decided from the values , anything they can't decide goes to fp_arith (out of line)
static FP_NOINLINE void fp_arith_fb(u32 op, u32 k, u32 s, u32 n, f64 a, f64 b, f64 c)
{
	fp_arith(op, k, s, n, a, b, c);
}

//single results
static INLINE void fp_arith_s(u32 op, u32 k, u32 n, f64 a, f64 b, f64 c)
{
	f64 r = fp_calc(k, a, b, c);
	f64 v = ps_round_single(r);
	u64 vb = f64_bits(v);
	u32 e = (u32)(vb >> 52) & 0x7FF;
	u32 f = fpscr;
	//normal f32 range (not the edges) , no halfway double tail , no enables/ni
	bool ok = e > FP_S_EMIN && e < 1150 && (f64_bits(r) & 0x1FFFFFFF) != 0x10000000;
	if (ok && v == r)
		ok = fp_dexact_s(k, a, b, c, r);
	//exact zeros of add/sub/frsp
	if (!(vb << 1) && r == 0 && (k == FK_ADD || k == FK_SUB || k == FK_RSP))
		ok = true;
	if (!ok || (f & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE | FPSCR_NI)))
	{
		fp_arith_fb(op, k, 1, n, a, b, c);
		return;
	}
	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (v != r)
		nf |= fp_inexact_bits(f, v, r);
	if (n)
		v = fp_neg(v);
	nf |= fp_fprf(v) << 12;
	fpscr = nf;
	fp_store(ofD, 1, v);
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
	if (!((e > 1 && e < 0x7FE) || !(rbt << 1)) || (f & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE | FPSCR_NI)))
	{
		fp_arith_fb(op, k, 0, 0, a, b, 0);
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
			nf |= fp_inexact_bits(f, r, r);
		else
			nf |= FPSCR_FI | FPSCR_XX | ((f & FPSCR_XX) ? 0 : FPSCR_FX) | (((f64_bits(t) ^ rbt) >> 63) ? FPSCR_FR : 0);
	}
	nf |= fp_fprf(r) << 12;
	fpscr = nf;
	fpr[ofD].ps0 = r;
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
	    (f & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE | FPSCR_NI)))
	{
		fp_arith_fb(op, k, 0, 0, a, b, c);
		return;
	}
	//mul : x - r = a*c - r , div : x - r = (a - r*b) / b
	f64 t = k == FK_MUL ? fma(a, c, fp_neg(r)) : fma(fp_neg(r), b, a);
	u64 tb = f64_bits(t) ^ (k == FK_MUL ? 0 : (f64_bits(b) & FP_SIGN));
	u32 nf = f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	if (t != 0)
	{
		if (f & FPSCR_RN)
			nf |= fp_inexact_bits(f, r, r);
		else
			nf |= FPSCR_FI | FPSCR_XX | ((f & FPSCR_XX) ? 0 : FPSCR_FX) | (((tb ^ rbt) >> 63) ? FPSCR_FR : 0);
	}
	nf |= fp_fprf(r) << 12;
	fpscr = nf;
	fpr[ofD].ps0 = r;
	if (ofRc)
		cr_cr1();
}
#else
#define fp_arith_dmul(op, k, a, b, c) fp_arith(op, k, 0, 0, a, b, c)
#endif

#define FPA (fpr[ofA].ps0)
#define FPB (fpr[ofB].ps0)
#define FPC (fpr[ofC].ps0)
//single multiplies see frC rounded (fp_round_c)
#define FPCS (fp_round_c(fpr[ofC].ps0))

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
//the manual only guarantees 1/4096 , we return 1/frB in double rounded to single (deterministic ,
//correctly rounded for single frB , a double frB may double round)
//fr/fi are undefined , cleared , xx is not touched
cpu_op(fresx)
{
	if (fp_check())
		return;
	u32 D = ofD;
	u64 bb = fp_rbits(ofB);
	u32 old = fpscr;
	u32 f = old & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	u32 exc = 0;
	f64 v;
	bool wr = true;
	if (fp_isnan_b(bb))
	{
		if (fp_issnan_b(bb))
		{
			exc = FPSCR_VXSNAN;
			wr = !(old & FPSCR_VE);
		}
		v = bits_f64(fp_qnan_b(bb, 1));
	}
	else if (fp_iszero_b(bb))
	{
		exc = FPSCR_ZX;
		wr = !(old & FPSCR_ZE);
		v = bits_f64((bb & FP_SIGN) | FP_EXP);
	}
	else
	{
		f64 b = bits_f64(bb);
		hfp_clear();
		fp_dep(b);
		v = ps_round_single(1.0 / b);
		fp_dep(v);
		u32 fl = hfp_flags();
		if (fl & HF_OVF)
			exc |= FPSCR_OX;
		if ((fl & HF_UNF) || (fp_abs(v) < 0x1p-126 && (fl & HF_INEX)))
			exc |= FPSCR_UX;
		if ((old & FPSCR_NI) && fp_abs(v) < 0x1p-126)
			v = bits_f64(f64_bits(v) & FP_SIGN);
	}
	if (wr)
	{
		f |= fp_fprf_s(v) << 12;
		fp_store(D, 1, v);
	}
	else
		f |= old & FPSCR_FPRF;
	fpscr = f;
	fpscr_raise(exc);
	if (ofRc)
		cr_cr1();
	fp_fe_check(exc);
}

//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
cpu_op(fmulsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MUL, 0, FPA, 0, FPCS);
}

//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MSUB, 0, FPA, FPB, FPCS);
}

//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MADD, 0, FPA, FPB, FPCS);
}

//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MSUB, 1, FPA, FPB, FPCS);
}

//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddsx)
{
	if (fp_check())
		return;
	fp_arith_s(op, FK_MADD, 1, FPA, FPB, FPCS);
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
//a single op : ps1 = ps0 as well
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
	fp_wbits(ofD, fp_rbits(FPA >= 0.0 ? ofC : ofB));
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
//the manual only guarantees 1/4096 , we return 1.0/sqrt(frB) in double (deterministic , two ieee roundings ,
//not always the correctly rounded 1/sqrt)
//fr/fi are undefined , cleared
cpu_op(frsqrtex)
{
	if (fp_check())
		return;
	u32 D = ofD;
	u64 bb = fp_rbits(ofB);
	u32 old = fpscr;
	u32 f = old & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF);
	u32 exc = 0;
	bool wr = true;
	f64 v;
	if (fp_isnan_b(bb))
	{
		if (fp_issnan_b(bb))
		{
			exc = FPSCR_VXSNAN;
			wr = !(old & FPSCR_VE);
		}
		v = bits_f64(fp_qnan_b(bb, 0));
	}
	else if (fp_iszero_b(bb))
	{
		exc = FPSCR_ZX;
		wr = !(old & FPSCR_ZE);
		v = bits_f64((bb & FP_SIGN) | FP_EXP);
	}
	else if (bb >> 63)
	{
		exc = FPSCR_VXSQRT;
		wr = !(old & FPSCR_VE);
		v = bits_f64(FP_DNAN);
	}
	else
		v = 1.0 / sqrt(bits_f64(bb));
	if (wr)
	{
		f |= fp_fprf(v) << 12;
		fpr[D].ps0 = v;
	}
	else
		f |= old & FPSCR_FPRF;
	fpscr = f;
	fpscr_raise(exc);
	if (ofRc)
		cr_cr1();
	fp_fe_check(exc);
}

//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MSUB, 0, 0, FPA, FPB, FPC);
}

//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MADD, 0, 0, FPA, FPB, FPC);
}

//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MSUB, 0, 1, FPA, FPB, FPC);
}

//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddx)
{
	if (fp_check())
		return;
	fp_arith(op, FK_MADD, 0, 1, FPA, FPB, FPC);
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
	fp_wbits(ofD, fp_rbits(ofB) ^ FP_SIGN);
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
	fp_wbits(ofD, fp_rbits(ofB));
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
	fp_wbits(ofD, fp_rbits(ofB) | FP_SIGN);
	if (ofRc)
		cr_cr1();
}

//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
cpu_op(fabsx)
{
	if (fp_check())
		return;
	fp_wbits(ofD, fp_rbits(ofB) & ~FP_SIGN);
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
