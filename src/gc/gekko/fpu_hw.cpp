#include "fpu_hw.h"
#include "cpu_ops_fp.h"

//the fpu , integers only . every rule here is measured (docs/hw/FPU.md) , not from the manual
//two lanes : ps0 ops see the registers as they are , the ps1 lane sees its operands cut to 24 bits (frC 25) , the scalar
//single ops run it too , on the cut ps0 operands , and write its result to ps1

#define HW_SIGN 0x8000000000000000ull
#define HW_INF 0x7FF0000000000000ull
#define HW_FRAC 0x000FFFFFFFFFFFFFull
#define HW_ONE 0x0010000000000000ull	//the implied bit
#define HW_QBIT 0x0008000000000000ull
#define HW_DNAN 0x7FF8000000000000ull
#define HW_SMAX 0x47EFFFFFE0000000ull	//largest single

//what the ps1 lane does w/ an operand (fl of hw_fma / hw_div) : its 24 bits may be 0 w/ the value still nonzero
#define L1_A 1
#define L1_B 2
#define L1_C 4

struct hres
{
	u64 v;
	u32 f;//fpscr bits raised , fi fr too
	bool nw;//an enabled ve / ze : the target is kept
	bool wr;//ue / oe wrapped the exponent
};

static INLINE u32 hw_exp(u64 v)
{
	return (u32)(v >> 52) & 0x7FF;
}
static INLINE u32 hw_clz64(u64 v)
{
	u32 h = (u32)(v >> 32);
	return h ? (u32)__builtin_clz(h) : (u32)v ? 32 + (u32)__builtin_clz((u32)v)
	                                          : 64;
}
static INLINE u64 hw_ps1(u32 r)
{
	u64 v;
	memcpy(&v, &fpr[r].ps1, 8);
	return v;
}
//a < 0 or nan , fsel's test
static INLINE bool hw_neg(u64 v)
{
	return fp_isnan_b(v) || ((v >> 63) && !fp_iszero_b(v));
}

//finite nonzero -> mantissa w/ bit 52 set , biased exponent (can go below 1)
//l1 : a nonzero whose 24 bits are all 0 (fpu_ps1) has the mantissa 0
static u64 hw_unpack(u64 v, s32* e, u32 l1)
{
	u64 m = v & HW_FRAC;
	*e = (s32)hw_exp(v);
	if (*e)
		return m | HW_ONE;
	if (l1 && m == 1)
		m = 0;
	if (!m)
	{
		*e = 1;
		return 0;
	}
	u32 s = hw_clz64(m) - 11;
	*e = 1 - (s32)s;
	return m << s;
}

//round + pack , value = m * 2^(e - 1023 - 63) , m bit 63 set , bit 0 sticky
static hres hw_round(u64 s, s32 e, u64 m, u32 fs, bool sgl)
{
	hres r = { 0, 0, false, false };
	const u32 n = sgl ? 40 : 11;//bits dropped
	const s32 emin = sgl ? 897 : 1, emax = sgl ? 1150 : 2046, wrap = sgl ? 192 : 1536;
	bool tiny = e < emin;
	if (tiny && (fs & FPSCR_UE))
	{
		e += wrap;
		r.f |= FPSCR_UX;
		r.wr = true;
		tiny = false;
	}
	else if (tiny)
	{
		//ni : tiny before rounding -> 0 , inexact even if it wasn't
		if (fs & FPSCR_NI)
		{
			r.v = s;
			r.f = FPSCR_UX | FPSCR_XX | FPSCR_FI;
			return r;
		}
		u32 k = (u32)(emin - e);
		m = k > 63 ? 1 : (m >> k) | (u64)((m << (64 - k)) != 0);
		e = emin;
	}
	u64 lo = m & ((1ull << n) - 1), half = 1ull << (n - 1), q = m >> n;
	bool up = false;
	switch (fs & FPSCR_RN)
	{
	case 0:
		up = lo > half || (lo == half && (q & 1));
		break;
	case 2:
		up = lo && !s;
		break;
	case 3:
		up = lo && s;
		break;
	}
	q += up;
	if (lo)
		r.f |= FPSCR_XX | FPSCR_FI | (up ? FPSCR_FR : 0) | (tiny ? FPSCR_UX : 0);
	if (q >> (64 - n))
		q >>= 1, e++;
	if (e > emax && q >> (63 - n))
	{
		r.f |= FPSCR_OX;
		if (!(fs & FPSCR_OE))
		{
			//fr stays the plain round up bit
			bool inf = (fs & FPSCR_RN) == 0 || (fs & FPSCR_RN) == (s ? 3u : 2u);
			r.f |= FPSCR_XX | FPSCR_FI;
			r.v = s | (inf ? HW_INF : sgl ? HW_SMAX
			                              : HW_INF - 1);
			return r;
		}
		e -= wrap;
		r.wr = true;
	}
	if (sgl)
		q <<= 29;
	if (q & HW_ONE)
		//a wrapped one of a double operand can be out of the 11 bits
		r.v = s | (u64)((e & 0x3FF) | (e > 0x3FF ? 0x400 : 0)) << 52 | (q & HW_FRAC);
	else if (!sgl || !q)
		r.v = s | q;
	else
	{
		u32 k = hw_clz64(q) - 11;
		r.v = s | (u64)(e - (s32)k) << 52 | ((q << k) & HW_FRAC);
	}
	return r;
}

static hres hw_nan(u64 v, u32 f, u32 fs, bool sgl)
{
	v |= HW_QBIT;
	return { sgl ? v & ~FPU_S_LOW : v, f, f && (fs & FPSCR_VE), false };
}
static hres hw_inval(u32 f, u32 fs)
{
	return { HW_DNAN, f, (fs & FPSCR_VE) != 0, false };
}

//53 x 64 bits
static u64 hw_mul(u64 a, u64 b, u64* lo)
{
	u32 ah = (u32)(a >> 32), al = (u32)a, bh = (u32)(b >> 32), bl = (u32)b;
	u64 ll = (u64)al * bl, lh = (u64)al * bh, hl = (u64)ah * bl, hh = (u64)ah * bh;
	u64 mid = (ll >> 32) + (u32)lh + (u32)hl;
	*lo = mid << 32 | (u32)ll;
	return hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
}

#define HF_B 1		//+ b
#define HF_C 2		//* c
#define HF_SUB 4	//- b
#define HF_NEG 8	//the result negated (not a nan)
//a , a+b , a*c , a*c+b , exact and then rounded once
static hres hw_fma(u64 a, u64 b, u64 c, u32 k, u32 fs, bool sgl, u32 l1)
{
	const bool ub = (k & HF_B) != 0, uc = (k & HF_C) != 0;
	bool imz = uc && ((fp_isinf_b(a) && fp_iszero_b(c)) || (fp_iszero_b(a) && fp_isinf_b(c)));
	//the first nan of a , b , c
	if (fp_isnan_b(a) || (ub && fp_isnan_b(b)) || (uc && fp_isnan_b(c)))
	{
		u32 f = (fp_issnan_b(a) || (ub && fp_issnan_b(b)) || (uc && fp_issnan_b(c))) ? FPSCR_VXSNAN : 0;
		return hw_nan(fp_isnan_b(a) ? a : (ub && fp_isnan_b(b)) ? b
		                                                        : c,
		              f | (imz ? FPSCR_VXIMZ : 0), fs, sgl);
	}
	if (imz)
		return hw_inval(FPSCR_VXIMZ, fs);
	if (k & HF_SUB)
		b ^= HW_SIGN;
	const u64 neg = (k & HF_NEG) ? HW_SIGN : 0, zs = (fs & FPSCR_RN) == 3 ? HW_SIGN : 0;
	const u64 sp = (a ^ (uc ? c : 0)) & HW_SIGN, sb = b & HW_SIGN;
	const bool pinf = fp_isinf_b(a) || (uc && fp_isinf_b(c)), pz = fp_iszero_b(a) || (uc && fp_iszero_b(c));
	const bool bz = !ub || fp_iszero_b(b);
	if (pinf || (ub && fp_isinf_b(b)))
	{
		if (pinf && ub && fp_isinf_b(b) && sp != sb)
			return hw_inval(FPSCR_VXISI, fs);
		return { ((pinf ? sp : sb) ^ neg) | HW_INF, 0, false, false };
	}
	if (pz && bz)
		return { (!ub || sp == sb ? sp : zs) ^ neg, 0, false, false };

	//128 bit sums , top bit at 61 of the high half
	s32 ep = 0, eb = 0;
	u64 ph = 0, pl = 0, qh = 0, ql = 0;
	if (!pz)
	{
		ph = hw_unpack(a, &ep, l1 & L1_A) << 9;
		if (uc)
		{
			s32 ec;
			u64 mc = hw_unpack(c, &ec, l1 & L1_C);
			//a single multiply takes 25 bits of frC , half up in every rounding mode , silently
			if (sgl)
				mc = (mc & ~0xFFFFFFFull) + ((mc & 0x8000000) << 1);
			ph = hw_mul(ph, mc << 10, &pl);
			ep += ec - 1023 + 1;
			ph = ph << 1 | pl >> 63;
			pl <<= 1;
		}
		if (!(ph | pl))
			ep = -5000;//nonzero w/ no bits
		u32 n = ph ? hw_clz64(ph) : 2;
		if (n > 2)
		{
			n -= 2;
			ph = ph << n | pl >> (64 - n);
			pl <<= n;
			ep -= (s32)n;
		}
	}
	if (!bz)
	{
		qh = hw_unpack(b, &eb, l1 & L1_B) << 9;
		if (!qh)
			eb = -5000;
	}
	u64 s = sp;
	if (pz)
		ph = qh, pl = ql, ep = eb, s = sb;
	else if (!bz)
	{
		if (eb > ep || (eb == ep && qh > ph))
		{
			u64 th = ph, tl = pl;
			ph = qh, pl = ql, qh = th, ql = tl;
			s32 x = ep;
			ep = eb, eb = x;
			s = sb;
		}
		u32 n = (u32)(ep - eb);
		if (n >= 127)
			ql = (qh | ql) != 0, qh = 0;
		else
		{
			u64 st = 0;
			if (n >= 64)
			{
				st = ql != 0;
				ql = qh, qh = 0;
				n -= 64;
			}
			if (n)
			{
				st |= (ql << (64 - n)) != 0;
				ql = ql >> n | qh << (64 - n);
				qh >>= n;
			}
			ql |= st;
		}
		if (sp != sb)
		{
			u64 l = pl - ql;
			ph = ph - qh - (pl < ql);
			pl = l;
			if (!(ph | pl))
				return { zs ^ neg, 0, false, false };
		}
		else
		{
			pl += ql;
			ph += qh + (pl < ql);
		}
	}
	if (!(ph | pl))
		//only nonzeros w/o bits left
		return { (!ub ? s : !pz && bz && l1 == L1_C && (a >> 63) ? sb
		                                                         : zs) ^
		         neg,
		         0, false, false };
	if (!ph)
		ph = pl, pl = 0, ep -= 64;
	u32 n = hw_clz64(ph);
	if (n)
		ph = ph << n | pl >> (64 - n), pl <<= n;
	hres r = hw_round(s, ep + 2 - (s32)n, ph | (pl != 0), fs, sgl);
	r.v ^= neg;
	return r;
}

static hres hw_div(u64 a, u64 b, u32 fs, bool sgl, u32 l1)
{
	if (fp_isnan_b(a) || fp_isnan_b(b))
		return hw_nan(fp_isnan_b(a) ? a : b, fp_issnan_b(a) || fp_issnan_b(b) ? FPSCR_VXSNAN : 0, fs, sgl);
	u64 s = (a ^ b) & HW_SIGN;
	if (fp_isinf_b(a))
	{
		if (fp_isinf_b(b))
			return hw_inval(FPSCR_VXIDI, fs);
		return { s | HW_INF, 0, false, false };
	}
	if (fp_isinf_b(b))
		return { s, 0, false, false };
	if (fp_iszero_b(b))
	{
		if (fp_iszero_b(a))
			return hw_inval(FPSCR_VXZDZ, fs);
		return { s | HW_INF, FPSCR_ZX, (fs & FPSCR_ZE) != 0, false };
	}
	if (fp_iszero_b(a))
		return { s, 0, false, false };
	s32 ea, eb;
	u64 ma = hw_unpack(a, &ea, l1 & L1_A), mb = hw_unpack(b, &eb, l1 & L1_B), q = 0;
	if (!ma && mb)
		//nonzero w/o bits : a 0 by the rounding mode , then b's sign
		return { (b & HW_SIGN) ^ ((fs & FPSCR_RN) == 3 ? HW_SIGN : 0), 0, false, false };
	s32 e = ea - eb + 1023;
	if (ma < mb)
		ma <<= 1, e--;
	for (u32 i = 0; i < 64; i++)
	{
		q <<= 1;
		if (ma >= mb)
			ma -= mb, q |= 1;
		ma <<= 1;
	}
	return hw_round(s, e, q | (ma != 0), fs, sgl);
}

//moves : 24 bits by rn , the exponent stays 11 bits . nans round like numbers here (ps_sel , ps_sum1's ps0)
static u64 hw_rnd24(u64 v, u32 fs)
{
	u64 lo = v & FPU_S_LOW;
	bool up = false;
	switch (fs & FPSCR_RN)
	{
	case 0:
		up = lo > 0x10000000 || (lo == 0x10000000 && (v & 0x20000000));
		break;
	case 2:
		up = lo && !(v >> 63);
		break;
	case 3:
		up = lo && (v >> 63);
		break;
	}
	u64 q = v & ~FPU_S_LOW;
	if (!up)
		return q;
	q += 0x20000000;
	if (hw_exp(q) != hw_exp(v))
	{
		//a double denormal loses the carry
		if (!hw_exp(v))
			return v & HW_SIGN;
		if (hw_exp(v) == 0x7FF)
			return (v & HW_SIGN) | 0x4000000000000000ull;
	}
	return q;
}
//ps_mr .. and merges : nans are cut
static u64 hw_mv24(u64 v, u32 fs)
{
	return fp_isnan_b(v) ? v & ~FPU_S_LOW : hw_rnd24(v, fs);
}
//a ps0 frC in the ps1 lane : 25 bits , 24 when denormal
static u64 hw_cut_c(u64 v)
{
	return fp_isnan_b(v) || !hw_exp(v) ? fpu_ps1(v) : v & ~0xFFFFFFFull;
}

//fprf of a result , single denormals are denormals , a wrapped one is normal whatever its bits say
static u32 hw_fprf(u64 v, bool sgl, bool wr)
{
	if (wr)
		return (v >> 63) ? 0x8 : 0x4;
	return sgl ? fp_fprf_s(bits_f64(v)) : fp_fprf(bits_f64(v));
}

//estimates , linear segments . a segment's values are 15 + 10 (11) bits
const u16 fpu_res_tab[32][2] = {
	{ 32764, 993 }, { 31772, 935 }, { 30837, 881 }, { 29956, 832 }, { 29124, 787 }, { 28337, 746 }, { 27592, 708 }, { 26884, 672 }, { 26212, 639 }, { 25573, 609 }, { 24964, 581 }, { 24384, 554 }, { 23830, 530 }, { 23300, 507 }, { 22794, 485 }, { 22309, 465 }, { 21844, 446 }, { 21398, 428 }, { 20971, 411 }, { 20559, 395 }, { 20164, 380 }, { 19784, 366 }, { 19415, 347 }, { 19068, 347 }, { 18722, 323 }, { 18399, 323 }, { 18076, 301 }, { 17775, 301 }, { 17474, 282 }, { 17192, 282 }, { 16910, 264 }, { 16646, 262 }
};
//first half : even biased exponents
const u16 fpu_rsq_tab[32][2] = {
	{ 46333, 1384 }, { 44951, 1267 }, { 43685, 1165 }, { 42520, 1077 }, { 41444, 999 }, { 40446, 930 }, { 39516, 869 }, { 38648, 814 }, { 37834, 764 }, { 37070, 720 }, { 36350, 680 }, { 35671, 643 }, { 35028, 609 }, { 34419, 579 }, { 33841, 550 }, { 33291, 523 }, { 32762, 978 }, { 31785, 896 }, { 30890, 824 }, { 30066, 761 }, { 29305, 706 }, { 28599, 658 }, { 27942, 614 }, { 27328, 575 }, { 26753, 541 }, { 26213, 509 }, { 25704, 481 }, { 25223, 455 }, { 24769, 431 }, { 24338, 409 }, { 23929, 389 }, { 23540, 371 }
};

//a double denormal w/ the leading bit at 52
static u64 hw_norm(u64 v, s32* e)
{
	u64 m = hw_unpack(v, e, 0);
	return m & HW_FRAC;
}

static hres hw_res(u64 b, u32 fs, u32 l1)
{
	u64 s = b & HW_SIGN;
	hres r = { 0, 0, false, false };
	if (fp_isnan_b(b))
		return hw_nan(b, fp_issnan_b(b) ? FPSCR_VXSNAN : 0, fs, true);
	if (fp_isinf_b(b))
		return { s, 0, false, false };
	if (fp_iszero_b(b))
		return { s | HW_INF, FPSCR_ZX, (fs & FPSCR_ZE) != 0, false };
	s32 e;
	u32 t = fpu_res_mant(hw_norm(b, &e));
	s32 re = 2045 - e;
	r.f = (t & 1) ? FPSCR_FI : 0;
	if (re > 0x47E)
	{
		//max , not inf , in every rounding mode . the ps1 lane's nonzero w/o bits gives a fixed pattern , always -
		r.f |= FPSCR_OX;
		if (!(fs & FPSCR_OE))
		{
			r.f |= FPSCR_FI;
			r.v = (l1 && !((b & ~FPU_S_LOW) << 1) ? HW_SIGN : s) | HW_SMAX;
			return r;
		}
		if (l1 && !((b & ~FPU_S_LOW) << 1))
		{
			r.v = 0xF3DFFF0000000000ull;
			return r;
		}
		re -= 192;
	}
	else if (re < 0x381)
	{
		if (fs & FPSCR_UE)
		{
			r.f |= FPSCR_UX;
			r.wr = true;
			re += 192;
		}
		else if (fs & FPSCR_NI)
			return { s, FPSCR_UX | FPSCR_FI, false, false };
		else
		{
			//denormal , cut in every rounding mode
			u32 sh = (u32)(0x382 - re);
			u32 q = sh > 25 ? 0 : t >> sh;
			r.f = (sh > 25 || (t & ((1u << sh) - 1))) ? FPSCR_UX | FPSCR_FI : 0;
			r.v = s;
			if (!q)
				return r;
			u32 k = (u32)__builtin_clz(q) - 8;
			r.v |= (u64)(0x381 - k) << 52 | (u64)((q << k) & 0x7FFFFF) << 29;
			return r;
		}
	}
	r.v = s | (u64)(u32)re << 52 | (u64)((t >> 1) & 0x7FFFFF) << 29;
	return r;
}

static hres hw_rsqrte(u64 b, u32 fs, bool sgl, u32 l1)
{
	if (fp_isnan_b(b))
		return hw_nan(b, fp_issnan_b(b) ? FPSCR_VXSNAN : 0, fs, sgl);
	if (fp_iszero_b(b))
		return { (b & HW_SIGN) | HW_INF, FPSCR_ZX, (fs & FPSCR_ZE) != 0, false };
	//a nonzero w/o bits counts as negative
	if ((b >> 63) || (l1 && !((b & ~FPU_S_LOW) << 1)))
		return hw_inval(FPSCR_VXSQRT, fs);
	if (fp_isinf_b(b))
		return { 0, 0, false, false };
	s32 e;
	u64 m = hw_norm(b, &e);
	u64 v = fpu_rsq_norm(e, m);
	//a ps one below 2^-126 is a normal in fprf too
	return { sgl ? v & ~FPU_S_LOW : v, 0, false, sgl };
}

//ps_cmp* , ps1 : a nonzero w/o bits is a 0 but for frA against a 0 of its own sign
static void hw_ps_cmp(u32 op)
{
	const bool l = (op & 0x80) != 0, o = (op & 0x40) != 0;
	u64 a = l ? fpu_ps1(hw_ps1(ofA)) : fp_rbits(ofA);
	u64 b = l ? fpu_ps1(hw_ps1(ofB)) : fp_rbits(ofB);
	if (l)
	{
		bool ta = (a << 1) == 2, tb = (b << 1) == 2;
		if (tb)
			b = 0;
		if (ta && (tb || !fp_iszero_b(b) || ((a ^ b) >> 63)))
			a = 0;
	}
	u32 cc, x = 0;
	if (fp_isnan_b(a) || fp_isnan_b(b))
	{
		cc = 1;
		if (fp_issnan_b(a) || fp_issnan_b(b))
			x = FPSCR_VXSNAN | (o && !(fpscr & FPSCR_VE) ? FPSCR_VXVC : 0);
		else if (o)
			x = FPSCR_VXVC;
	}
	else if (a == b || (fp_iszero_b(a) && fp_iszero_b(b)))
		cc = 2;
	else if ((a ^ b) >> 63)
		cc = (a >> 63) ? 8 : 4;
	else
		cc = (a < b) != ((a >> 63) != 0) ? 8 : 4;
	cr_set_field(ofcrfD, cc);
	fpscr = (fpscr & ~FPSCR_FPCC) | (cc << 12);
	if (x)
	{
		fpscr_raise(x);
		fp_fe_check(x);
	}
}

static void hw_write(u32 D, u64 v0, u64 v1)
{
	memcpy(&fpr[D].ps0, &v0, 8);
	memcpy(&fpr[D].ps1, &v1, 8);
}

//ps moves , the marks go along
static void hw_move(u32 op, u32 xo, u32 xx)
{
	const u32 A = ofA, B = ofB, C = ofC, D = ofD;
	u64 v0, v1;
	u32 m0, m1;
	if (xo == 23)
	{
		//ps_sel
		u32 r0 = hw_neg(fp_rbits(A)) ? B : C;
		u32 r1 = hw_neg(fpu_ps1(hw_ps1(A))) ? B : C;
		v0 = hw_rnd24(fp_rbits(r0), fpscr);
		v1 = hw_ps1(r1);
		m0 = fpu_marked(r0, 0), m1 = fpu_marked(r1, 1);
	}
	else if (xx >= 528)
	{
		//ps_merge00 01 10 11
		v0 = (xx & 64) ? hw_ps1(A) & ~FPU_S_LOW : hw_mv24(fp_rbits(A), fpscr);
		v1 = (xx & 32) ? hw_ps1(B) : fp_rbits(B);
		m0 = fpu_marked(A, (xx >> 6) & 1), m1 = fpu_marked(B, (xx >> 5) & 1);
	}
	else
	{
		//ps_neg 40 , ps_mr 72 , ps_nabs 136 , ps_abs 264
		const u64 sc = (xx & 384) ? HW_SIGN : 0, sx = (xx & 160) ? HW_SIGN : 0;
		v0 = hw_mv24((fp_rbits(B) & ~sc) ^ sx, fpscr);
		v1 = (hw_ps1(B) & ~sc) ^ sx;
		m0 = fpu_marked(B, 0), m1 = fpu_marked(B, 1);
	}
	hw_write(D, v0, fpu_ps1(v1));
	fpu_mark(D, 0, m0);
	fpu_mark(D, 1, m1);
	if (ofRc)
		cr_cr1();
}

void fpu_op(u32 op)
{
	const u32 prim = op >> 26, xo = (op >> 1) & 31, xx = (op >> 1) & 1023;
	const bool ps = prim == 4;
	if (ps && !(xx & ~96u))
	{
		hw_ps_cmp(op);
		return;
	}
	if (ps && (xo == 23 || xo == 8 || xo == 16))
	{
		hw_move(op, xo, xx);
		return;
	}
	const u32 fs = fpscr, D = ofD;
	//the fields an op doesn't use are 0 , f0 is read for nothing then
	const u64 a0 = fp_rbits(ofA), b0 = fp_rbits(ofB), c0 = fp_rbits(ofC);
	const u64 a1 = fpu_ps1(hw_ps1(ofA)), b1 = fpu_ps1(hw_ps1(ofB)), c1 = fpu_ps1(hw_ps1(ofC));
	const u32 all = L1_A | L1_B | L1_C;
	hres x, y = { 0, 0, false, false };
	const bool sgl = prim != 63 || xo == 12;
	bool w1 = sgl;//ps1 is written
	u32 m0 = 1, m1 = 1;
	if (xo == 12 && prim == 63)
	{
		//frsp , ps1 is the cut b to single
		x = hw_fma(b0, 0, 0, 0, fs, true, 0);
		y = hw_fma(fpu_ps1(b0), 0, 0, 0, fs, true, all);
		if (!fp_iszero_b(b0) && !((b0 & ~FPU_S_LOW) << 1))
			y.v = (b0 & HW_SIGN) | HW_ONE;
	}
	else if (xo == 24)
	{
		//fres , ps_res
		x = hw_res(b0, fs, 0);
		y = hw_res(ps ? b1 : !hw_exp(b0) ? fpu_ps1(b0)
		                                 : b0,
		           fs, 1);
		if (fs & FPSCR_UE)
			m0 = m1 = 0;
	}
	else if (xo == 26)
	{
		//frsqrte , ps_rsqrte
		x = hw_rsqrte(b0, fs, ps, 0);
		if (ps)
			y = hw_rsqrte(b1, fs, true, 1);
		m0 = m1 = 0;
	}
	else if (ps && xo == 10)
	{
		//ps_sum0
		x = hw_fma(a0, b1, 0, HF_B, fs, true, L1_B);
		y.v = c1;
		m1 = fpu_marked(ofC, 1);
	}
	else if (ps && xo == 11)
	{
		//ps_sum1
		y = hw_fma(fpu_ps1(a0), b1, 0, HF_B, fs, true, L1_A | L1_B);
		x = { hw_rnd24(c0, fs), 0, false, false };
		m0 = fpu_marked(ofC, 0);
	}
	else if (ps && xo >= 12 && xo <= 15)
	{
		//ps_muls0 1 , ps_madds0 1
		const u64 c = (xo & 1) ? c1 : c0;
		const u32 k = xo < 14 ? HF_C : HF_B | HF_C;
		x = hw_fma(a0, b0, c, k, fs, true, (xo & 1) ? L1_C : 0);
		y = hw_fma(a1, b1, hw_cut_c(c), k, fs, true, all);
	}
	else
	{
		//div sub add mul msub madd nmsub nmadd
		u32 k = xo == 25 ? HF_C : xo < 22 ? HF_B
		                                  : HF_B | HF_C;
		if (xo == 20 || xo == 28 || xo == 30)
			k |= HF_SUB;
		if (xo >= 30)
			k |= HF_NEG;
		const u64 a = ps ? a1 : fpu_ps1(a0), b = ps ? b1 : fpu_ps1(b0), c = ps ? c1 : hw_cut_c(c0);
		if (xo == 18)
		{
			x = hw_div(a0, b0, fs, sgl, 0);
			if (sgl)
				y = hw_div(a, b, fs, true, all);
		}
		else
		{
			x = hw_fma(a0, b0, c0, k, fs, sgl, 0);
			if (sgl)
				y = hw_fma(a, b, c, k, fs, true, all);
		}
	}
	//a scalar's ps1 lane raises nothing
	if (!ps)
		y.f = 0, y.nw = false;
	if (!x.nw && !y.nw)
	{
		memcpy(&fpr[D].ps0, &x.v, 8);
		fpu_mark(D, 0, sgl && !x.wr && m0);
		if (w1)
		{
			u64 v = fpu_ps1(y.v);
			memcpy(&fpr[D].ps1, &v, 8);
			fpu_mark(D, 1, !y.wr && m1);
		}
	}
	//fr fi and the exceptions are both lanes' , fprf is ps0's (ps_sum1 : ps1's) unless that lane keeps the target
	const hres& p = ps && xo == 11 ? y : x;
	u32 f = fs & ~(FPSCR_FI | FPSCR_FR);
	if (!p.nw)
		f = (f & ~FPSCR_FPRF) | (hw_fprf(p.v, sgl, p.wr) << 12);
	u32 exc = x.f | y.f;
	fpscr = f | (exc & (FPSCR_FI | FPSCR_FR));
	exc &= ~(FPSCR_FI | FPSCR_FR);
	fpscr_raise(exc);
	if (ofRc)
		cr_cr1();
	fp_fe_check(exc);
}

//psq_st of one lane . float : the bits from 2^-126 up , below them a marked one is 0 , the others only give the 2^-127
//ones their fraction as it is . ints : the exponent is cut to a single's 8 bits first , then scaled , truncated , saturated
u32 fpu_quant(u64 v, u32 t, s32 scale, u32 mark)
{
	u32 e = hw_exp(v), neg = (u32)(v >> 63);
	if (!(t & 4))
	{
		if (!fpu_isden(v))
			return f64_bits_to_f32(v);
		return neg << 31 | (e == 896 && !mark ? (u32)(v >> 29) & 0x7FFFFF : 0);
	}
	if (mark && fpu_isden(v))
		return 0;
	const bool sg = (t & 2) != 0;
	const s32 hi = (t & 1) ? (sg ? 32767 : 65535) : (sg ? 127 : 255), lo = sg ? -hi - 1 : 0;
	u32 x = ((e >> 3) & 0x80) | (e & 0x7F);
	s32 n = (s32)x - 127 + scale, r = 0;
	if (x == 255 || (x && n >= 16))
		r = neg ? lo : hi;
	else if (x && n >= 0)
	{
		r = (s32)(((v & HW_FRAC) | HW_ONE) >> (52 - n));
		if (neg)
			r = -r;
		r = r > hi ? hi : r < lo ? lo
		                         : r;
	}
	return (u32)r & ((t & 1) ? 0xFFFF : 0xFF);
}
