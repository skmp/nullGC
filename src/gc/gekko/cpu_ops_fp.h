#pragma once
//scalar fp arithmetic/compare/convert , fpscr ops (cpu_ops_fp.cpp)
//the host fp layer + result helpers here are usable by the ps ops too
#include "cpu_ops_common.h"
#include <cmath>

//the common cases run on the host fpu in double , host rounding = fpscr[rn] (fpscr_sync_host) . fr/fi come from the values ,
//for double madds from the host flags + a rerun in round toward zero . everything else (nan , inf , tiny , huge , ties
//that can't be decided , xe) goes to fpu_op (fpu_hw.cpp) , the measured hardware rules in integers
//i686 x87 builds double round (80 bit regs) , use sse2 math there

#define FP_NOINLINE __attribute__((noinline))

//host exception flags , normalized
#define HF_INV 1
#define HF_DZ 2
#define HF_OVF 4
#define HF_UNF 8
#define HF_INEX 16

//fp_dep(x) : x is "changed" here , orders the arithmetic between the flag clear/test
#if defined(__x86_64__) || (defined(__i386__) && defined(__SSE2_MATH__))
#define FP_DEP_REG "x"
#elif defined(__arm__) && defined(__ARM_PCS_VFP)
#define FP_DEP_REG "w"
#elif defined(__aarch64__)
#define FP_DEP_REG "w"
#elif defined(__powerpc__) || defined(__powerpc64__)
#define FP_DEP_REG "d"
#else
#define FP_DEP_REG "m"
#endif
#define fp_dep(x) __asm__ volatile("" : "+" FP_DEP_REG(x))

#if defined(__SSE2_MATH__)
//sse : mxcsr , flags ie de ze oe ue pe (0-5) , rc 13-14
INLINE u32 hfp_csr()
{
	u32 m;
	__asm__ volatile("stmxcsr %0" : "=m"(m));
	return m;
}
INLINE void hfp_set_csr(u32 m)
{
	__asm__ volatile("ldmxcsr %0" : : "m"(m));
}
INLINE void hfp_clear()
{
	hfp_set_csr(hfp_csr() & ~0x3F);
}
INLINE u32 hfp_flags()
{
	u32 m = hfp_csr();
	return (m & 1) | ((m >> 1) & 0x1E);
}
INLINE u32 hfp_round_rz()
{
	u32 m = hfp_csr();
	hfp_set_csr(m | 0x6000);
	return m;
}
INLINE void hfp_round_restore(u32 m)
{
	hfp_set_csr(m);
}
#elif defined(__arm__) && defined(__ARM_PCS_VFP)
//vfp : fpscr , flags ioc dzc ofc ufc ixc (0-4) , rmode 22-23
INLINE u32 hfp_csr()
{
	u32 m;
	__asm__ volatile("vmrs %0, fpscr" : "=r"(m));
	return m;
}
INLINE void hfp_set_csr(u32 m)
{
	__asm__ volatile("vmsr fpscr, %0" : : "r"(m));
}
INLINE void hfp_clear()
{
	hfp_set_csr(hfp_csr() & ~0x9F);
}
INLINE u32 hfp_flags()
{
	return hfp_csr() & 0x1F;
}
INLINE u32 hfp_round_rz()
{
	u32 m = hfp_csr();
	hfp_set_csr(m | 0x00C00000);
	return m;
}
INLINE void hfp_round_restore(u32 m)
{
	hfp_set_csr(m);
}
#else
//fenv
INLINE void hfp_clear()
{
	feclearexcept(FE_ALL_EXCEPT);
}
INLINE u32 hfp_flags()
{
	int e = fetestexcept(FE_ALL_EXCEPT);
	return ((e & FE_INVALID) ? HF_INV : 0) | ((e & FE_DIVBYZERO) ? HF_DZ : 0) | ((e & FE_OVERFLOW) ? HF_OVF : 0) | ((e & FE_UNDERFLOW) ? HF_UNF : 0) | ((e & FE_INEXACT) ? HF_INEX : 0);
}
INLINE u32 hfp_round_rz()
{
	u32 m = (u32)fegetround();
	fesetround(FE_TOWARDZERO);
	return m;
}
INLINE void hfp_round_restore(u32 m)
{
	fesetround((int)m);
}
#endif

//ps0 raw bits straight from/to memory , never through an fp register (x87 loads quiet snans)
INLINE u64 fp_rbits(u32 r)
{
	u64 v;
	memcpy(&v, &fpr[r].ps0, 8);
	return v;
}
INLINE void fp_wbits(u32 r, u64 v)
{
	memcpy(&fpr[r].ps0, &v, 8);
}

//value classes on raw bits
#define FP_SIGN 0x8000000000000000ull
#define FP_EXP 0x7FF0000000000000ull
#define FP_FRAC 0x000FFFFFFFFFFFFFull
#define FP_QBIT 0x0008000000000000ull
#define FP_DNAN 0x7FF8000000000000ull	//default qnan
//f32 min normal exp , as a double exp field
#define FP_S_EMIN 897

INLINE bool fp_isnan_b(u64 v)
{
	return (v & ~FP_SIGN) > FP_EXP;
}
INLINE bool fp_issnan_b(u64 v)
{
	return fp_isnan_b(v) && !(v & FP_QBIT);
}
INLINE bool fp_isinf_b(u64 v)
{
	return (v & ~FP_SIGN) == FP_EXP;
}
INLINE bool fp_iszero_b(u64 v)
{
	return (v & ~FP_SIGN) == 0;
}
INLINE f64 fp_abs(f64 v)
{
	return bits_f64(f64_bits(v) & ~FP_SIGN);
}
INLINE f64 fp_neg(f64 v)
{
	return bits_f64(f64_bits(v) ^ FP_SIGN);
}
//fprf of a single result held as a double (f32 denormal range is a double normal)
INLINE u32 fp_fprf_s(f64 v)
{
	u64 b = f64_bits(v);
	u32 e = (u32)(b >> 52) & 0x7FF;
	bool neg = (b >> 63) != 0;
	if (e != 0x7FF && e < FP_S_EMIN && (b << 1))
		return neg ? 0x18 : 0x14;
	return fp_fprf(v);
}

//gekko : single precision multiplies (fmuls , fmadds family , ps mul/madd) feed frC to the
//multiplier rounded to 25 significant bits (low 28 fraction bits dropped , round half up in magnitude , any rn)
//a no op for single values , only doubles in frC see it
INLINE f64 fp_round_c(f64 c)
{
	u64 v = f64_bits(c);
	if ((v & FP_EXP) == FP_EXP)
		return c;
	return bits_f64((v + 0x08000000) & 0xFFFFFFFFF0000000ull);
}

//a*c+b , fused , one rounding
//when the product is exact in double (both <= 26 significant bits , no under/overflow) plain mul+add is fused
//(this also covers single*single) , else fma() (software on armhf vfpv3 , slow but correct)
INLINE f64 fp_fmadd(f64 a, f64 c, f64 b)
{
	u64 ab = f64_bits(a);
	u64 cb = f64_bits(c);
	u32 ex = ((u32)(ab >> 52) & 0x7FF) + ((u32)(cb >> 52) & 0x7FF);
	if (!((ab | cb) & 0x07FFFFFF) && ex >= 1077 && ex <= 3068)
		return a * c + b;
	return fma(a, c, b);
}

//fp enabled exception -> program exception , when msr[fe0|fe1] (all modes treated as precise)
//exc : the exception bits this instruction set
INLINE bool fp_fe_check(u32 exc)
{
	if (!(msr & (MSR_FE0 | MSR_FE1)))
		return false;
	u32 t = exc | ((exc & FPSCR_VX_ALL) ? FPSCR_VX : 0);
	if (!((t >> 22) & fpscr & (FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE)))
		return false;
	exc_program(SRR1_PROG_FPE);
	return true;
}

//arithmetic kinds , operands are the a/b/c fields
enum
{
	FK_ADD,//a + b
	FK_SUB,//a - b
	FK_MUL,//a * c
	FK_DIV,//a / b
	FK_MADD,//a * c + b
	FK_MSUB,//a * c - b
	FK_RSP,//b (frsp)
};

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

//x + y rounded to s : was it exact (fast2sum , s - big is exact in every rounding mode)
INLINE bool fp_sum_exact(f64 x, f64 y, f64 s)
{
	bool xb = fp_abs(x) >= fp_abs(y);
	f64 big = xb ? x : y;
	f64 small = xb ? y : x;
	return s - big == small;
}

//single valued double (24 bit mantissa)
#define FP_SV(x) ((f64_bits(x) & 0x1FFFFFFF) == 0)
//a double denormal
INLINE bool fp_dden(f64 x)
{
	u64 b = f64_bits(x);
	return !(b & FP_EXP) && (b << 1);
}

//a * c (c 25 bits) exact in double : 24 bit a , no underflow
INLINE bool fp_prod_exact_s(f64 a, f64 c)
{
	u32 ex = ((u32)(f64_bits(a) >> 52) & 0x7FF) + ((u32)(f64_bits(c) >> 52) & 0x7FF);
	return FP_SV(a) && (ex >= 1077 || a == 0 || c == 0);
}

//the double result r of a single op : was it exact (r a normal single , or w/ one bit more)
INLINE bool fp_dexact_s(u32 k, f64 a, f64 b, f64 c, f64 r)
{
	switch (k)
	{
	case FK_ADD:
		return fp_sum_exact(a, b, r);
	case FK_SUB:
		return fp_sum_exact(a, fp_neg(b), r);
	case FK_MUL:
		//frC is 25 bits (fp_round_c) , a 24 bit frA gives an exact product
		return FP_SV(a);
	case FK_DIV: {
		//r 25 and b 24 bits , r * b is exact (no under/overflow)
		u32 eb = (u32)(f64_bits(b) >> 52) & 0x7FF;
		return FP_SV(b) && eb > 200 && eb < 1800 && r * b == a;
	}
	case FK_MADD:
		return fp_prod_exact_s(a, c) && fp_sum_exact(a * c, b, r);
	case FK_MSUB:
		return fp_prod_exact_s(a, c) && fp_sum_exact(a * c, fp_neg(b), r);
	default:
		return true;
	}
}

//fr/fi/xx for an inexact result v , r : the value it was rounded from (|v - r| > the error of r)
INLINE u32 fp_inexact_bits(u32 f, f64 v, f64 r)
{
	bool up;
	switch (f & FPSCR_RN)
	{
	case 0:
		up = fp_abs(v) > fp_abs(r);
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
	return up ? FPSCR_FI | FPSCR_XX | FPSCR_FR : FPSCR_FI | FPSCR_XX;
}

//one lane of a single op on the host , c as the multiplier sees it (fp_round_c , not a double denormal)
//true : v is right to the bit and *fi has its fr/fi/xx . false : fpu_op has to do it
//right are normal results (not the edges) and exact zeros , of any operands that get there
static INLINE bool fp_lane(u32 k, f64 a, f64 b, f64 c, u32 f, f64* v, u32* fi)
{
	f64 r = fp_calc(k, a, b, c);
	f64 s = ps_round_single(r);
	u32 e = (u32)(f64_bits(s) >> 52) & 0x7FF;
	*v = s;
	*fi = 0;
	if (e > FP_S_EMIN && e < 1150)
	{
		if (s == r)
			return fp_dexact_s(k, a, b, c, r);
		*fi = fp_inexact_bits(f, s, r);
		//a halfway tail of an inexact r would round twice
		return (f64_bits(r) & 0x1FFFFFFF) != 0x10000000 || fp_dexact_s(k, a, b, c, r);
	}
	if (r != 0)
		return false;
	switch (k)
	{
	case FK_ADD:
	case FK_SUB:
	case FK_RSP:
		return true;
	case FK_MUL:
		return a == 0 || c == 0;
	case FK_DIV:
		return a == 0;
	default:
		return fp_prod_exact_s(a, c);
	}
}

//fpscr after it , fl : fi/fr/xx of the lanes , v : the one fprf is of (normal or 0)
static INLINE void fp_lane_fpscr(u32 f, u32 fl, f64 v)
{
	u32 nf = (f & ~(FPSCR_FI | FPSCR_FR | FPSCR_FPRF)) | fl;
	if (fl & ~f & FPSCR_XX)
		nf |= FPSCR_FX;
	fpscr = nf | (fp_fprf(v) << 12);
}
