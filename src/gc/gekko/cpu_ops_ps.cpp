#include "cpu_ops_ps.h"

//paired singles
//each lane is a double , single ops compute in double and round to single when storing
//(no double rounding for +-*/ of single inputs , 53 >= 2*24+2 , madd rounds to odd first) , frC is fed
//through fp_round_c like fmuls , fpscr : fprf from ps0 , invalid/zx bits from
//both lanes , an enabled (ve/ze) exception leaves frD alone , ox/ux/xx/fr/fi are not tracked
//lanes move as raw bits (u64) , only arithmetic goes through f64 (x87 would quiet snans)
//psq : memory order == register order , a pair is one access , ps0 in the high half

#define PS_SIGN 0x8000000000000000ull
#define PS_DNAN 0x7FF8000000000000ull

enum
{
	PS_ADD,
	PS_SUB,
	PS_MUL,
	PS_DIV,
	PS_MADD,
	PS_MSUB,
	PS_NMADD,
	PS_NMSUB,
};

static INLINE bool ps_isnan(u64 v)
{
	return (v & ~PS_SIGN) > 0x7FF0000000000000ull;
}
static INLINE bool ps_issnan(u64 v)
{
	return ps_isnan(v) && !(v & 0x0008000000000000ull);
}
//quiet , then through the single format (the low payload bits go)
static INLINE u64 ps_qnan(u64 v)
{
	return f32_to_f64_bits(f64_bits_to_f32(v | 0x0008000000000000ull));
}

//fprf of a single result held as a double , single denormals classify as denormal
static INLINE u32 ps_fprf(u64 v)
{
	u32 e = (u32)(v >> 52) & 0x7FF;
	if (e && e < 1023 - 126)
		return (v >> 63) ? 0x18 : 0x14;
	if (ps_isnan(v))
		return 0x11;
	return fp_fprf(bits_f64(v));
}

//nan result , ppc picks the first nan of a , b , c , else the default qnan (invalid op)
//nmadd/nmsub do not negate nans , inf * 0 is invalid even w/ a nan frB (as fmadd)
template<int o>
static __attribute__((noinline)) u64 ps_lane_nan(u64 a, u64 b, u64 c, u32& x)
{
	const bool ub = o != PS_MUL;
	const bool uc = o == PS_MUL || o >= PS_MADD;
	if (ps_issnan(a) || (ub && ps_issnan(b)) || (uc && ps_issnan(c)))
		x |= FPSCR_VXSNAN;
	const bool imz = o >= PS_MADD && !ps_isnan(a) && !ps_isnan(c) && ((fp_isinf_b(a) && fp_iszero_b(c)) || (fp_iszero_b(a) && fp_isinf_b(c)));
	if (imz)
		x |= FPSCR_VXIMZ;
	if (ps_isnan(a))
		return ps_qnan(a);
	if (ub && ps_isnan(b))
		return ps_qnan(b);
	if (uc && ps_isnan(c))
		return ps_qnan(c);
	switch (o)
	{
	case PS_ADD:
	case PS_SUB:
		x |= FPSCR_VXISI;
		break;
	case PS_MUL:
		x |= FPSCR_VXIMZ;
		break;
	case PS_DIV:
		x |= ((a & ~PS_SIGN) == 0) ? FPSCR_VXZDZ : FPSCR_VXIDI;
		break;
	default:
		if (!imz)
			x |= FPSCR_VXISI;
		break;
	}
	return PS_DNAN;
}

//a*c+b , fused , for a single result
//single*single is exact in double , the sum is rounded once (rn) and then made round to odd from the
//2sum error , so the single rounding after it is correct (directed modes compose w/o help)
//doubles in a lane go through fp_fmadd , the single rounding after it may be a double rounding there
static INLINE f64 ps_fmadd_s(f64 a, f64 c, f64 b)
{
	u64 ab = f64_bits(a);
	u64 cb = f64_bits(c);
	u32 ex = ((u32)(ab >> 52) & 0x7FF) + ((u32)(cb >> 52) & 0x7FF);
	if (!((ab | cb) & 0x07FFFFFF) && ex >= 1077 && ex <= 3068)
	{
		f64 p = a * c;
		f64 r = p + b;
		u64 rv = f64_bits(r);
		if (!(fpscr & FPSCR_RN) && !(rv & 1) && ((rv >> 52) & 0x7FF) != 0x7FF)
		{
			f64 bv = r - p;
			f64 t = (p - (r - bv)) + (b - bv);
			if (t != 0)
				rv += ((rv ^ f64_bits(t)) >> 63) ? (u64)-1 : 1;
		}
		return bits_f64(rv);
	}
	return fp_fmadd(a, c, b);
}

//fi/fr/xx of the ps0 result v (from r) , like fp_arith_s , cheap checks first
//single operands give a correct single v , doubles in a lane may double round , fi/fr then describe the v written
template<int o>
static INLINE u32 ps_inexact(f64 a, f64 b, f64 c, f64 r, f64 v)
{
	const u32 k = o == PS_NMADD ? FK_MADD : o == PS_NMSUB ? FK_MSUB
	                                                      : (u32)o;
	u64 vb = f64_bits(v);
	u32 e = (u32)(vb >> 52) & 0x7FF;
	if (FP_SV(a) && FP_SV(b) && FP_SV(c))
	{
		if (e > FP_S_EMIN && e < 1150)
		{
			if (v != r)
				return fp_inexact_bits(fpscr, v, r);
			if (fp_dexact_s(k, a, b, c, r))
				return 0;
		}
		else if (!(vb << 1) && r == 0 && (k == FK_ADD || k == FK_SUB))
			return 0;
	}
	return fp_s_inexact_slow(k, a, b, c, v);
}

//one lane , a op b , a*c , a/b , a*c +- b
//ix : fi/fr/xx of this lane wanted (ps0)
template<int o, bool ix = false>
static INLINE u64 ps_lane(u64 ab, u64 bb, u64 cb, u32& x, u32* fi = 0)
{
	f64 a = bits_f64(ab), b = bits_f64(bb), c = bits_f64(cb);
	f64 r;
	if (o == PS_MUL || o >= PS_MADD)
		c = fp_round_c(c);
	switch (o)
	{
	case PS_ADD:
		r = a + b;
		break;
	case PS_SUB:
		r = a - b;
		break;
	case PS_MUL:
		r = a * c;
		break;
	case PS_DIV:
		r = a / b;
		break;
	case PS_MADD:
	case PS_NMADD:
		r = ps_fmadd_s(a, c, b);
		break;
	default:
		r = ps_fmadd_s(a, c, fp_neg(b));
		break;
	}
	if (r != r)
		return ps_lane_nan<o>(ab, bb, f64_bits(c), x);
	if (o == PS_DIV && b == 0 && a - a == 0)
		x |= FPSCR_ZX;
	f64 v = ps_round_single(r);
	if (ix && !(o == PS_DIV && b == 0))
		*fi = ps_inexact<o>(a, b, c, r, v);
	u64 rv = f64_bits(v);
	if (o >= PS_NMADD)
		rv ^= PS_SIGN;
	return rv;
}

//write frD , fprf , fi/fr (fi : of ps0) , cr1
static INLINE void ps_done(u32 op, u64 r0, u64 r1, u32 x, u32 fi = 0)
{
	fpscr &= ~(FPSCR_FI | FPSCR_FR);
	if (x)
	{
		fpscr_raise(x);
		if (((x & FPSCR_VX_ALL) && (fpscr & FPSCR_VE)) || ((x & FPSCR_ZX) && (fpscr & FPSCR_ZE)))
		{
			if (ofRc)
				cr_cr1();
			return;
		}
	}
	if (fi)
		fpscr_raise(fi);
	ps_set_raw(ofD, r0, r1);
	fpscr_set_fprf(ps_fprf(r0));
	if (ofRc)
		cr_cr1();
}

//moves , both lanes , no rounding , no fpscr
static INLINE void ps_move(u32 op, u64 r0, u64 r1)
{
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

//lane ops
template<int o>
static INLINE void ps_arith(u32 op, u64 a0, u64 a1, u64 b0, u64 b1, u64 c0, u64 c1)
{
	u32 x = 0, fi = 0;
	u64 r0 = ps_lane<o, true>(a0, b0, c0, x, &fi);
	u64 r1 = ps_lane<o>(a1, b1, c1, x);
	ps_done(op, r0, r1, x, fi);
}

#define PS_ARITH(name, o)                                                                                    \
	cpu_op(name)                                                                                             \
	{                                                                                                        \
		if (ps_check())                                                                                      \
			return;                                                                                          \
		ps_arith<o>(op, ps0_raw(ofA), ps1_raw(ofA), ps0_raw(ofB), ps1_raw(ofB), ps0_raw(ofC), ps1_raw(ofC)); \
	}

//ordered = 0 : snan -> vxsnan ; ordered = 1 : snan -> vxsnan (+vxvc if !ve) , qnan -> vxvc
static INLINE void ps_cmp(u32 op, u64 a, u64 b, bool ordered)
{
	u32 cc = fp_cmp_cc(bits_f64(a), bits_f64(b));
	fpscr = (fpscr & ~FPSCR_FPCC) | (cc << 12);
	cr_set_field(ofcrfD, cc);
	if (cc == 1)
	{
		u32 x = 0;
		if (ps_issnan(a) || ps_issnan(b))
		{
			x = FPSCR_VXSNAN;
			if (ordered && !(fpscr & FPSCR_VE))
				x |= FPSCR_VXVC;
		}
		else if (ordered)
			x = FPSCR_VXVC;
		if (x)
			fpscr_raise(x);
	}
}

//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(ps_cmpu0)
{
	if (ps_check())
		return;
	ps_cmp(op, ps0_raw(ofA), ps0_raw(ofB), false);
}

//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(ps_cmpo0)
{
	if (ps_check())
		return;
	ps_cmp(op, ps0_raw(ofA), ps0_raw(ofB), true);
}

//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
cpu_op(ps_cmpu1)
{
	if (ps_check())
		return;
	ps_cmp(op, ps1_raw(ofA), ps1_raw(ofB), false);
}

//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
cpu_op(ps_cmpo1)
{
	if (ps_check())
		return;
	ps_cmp(op, ps1_raw(ofA), ps1_raw(ofB), true);
}

//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
//d0 = a0 + b1 , d1 = c1
cpu_op(ps_sum0)
{
	if (ps_check())
		return;
	u32 x = 0, fi = 0;
	u64 c1 = ps1_raw(ofC);
	u64 r0 = ps_lane<PS_ADD, true>(ps0_raw(ofA), ps1_raw(ofB), 0, x, &fi);
	ps_done(op, r0, c1, x, fi);
}

//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
//d0 = c0 , d1 = a0 + b1
cpu_op(ps_sum1)
{
	if (ps_check())
		return;
	u32 x = 0;
	u64 c0 = ps0_raw(ofC);
	u64 r1 = ps_lane<PS_ADD>(ps0_raw(ofA), ps1_raw(ofB), 0, x);
	ps_done(op, c0, r1, x);
}

//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
//both lanes * c0
cpu_op(ps_muls0)
{
	if (ps_check())
		return;
	u64 c = ps0_raw(ofC);
	ps_arith<PS_MUL>(op, ps0_raw(ofA), ps1_raw(ofA), 0, 0, c, c);
}

//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
cpu_op(ps_muls1)
{
	if (ps_check())
		return;
	u64 c = ps1_raw(ofC);
	ps_arith<PS_MUL>(op, ps0_raw(ofA), ps1_raw(ofA), 0, 0, c, c);
}

//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
cpu_op(ps_madds0)
{
	if (ps_check())
		return;
	u64 c = ps0_raw(ofC);
	ps_arith<PS_MADD>(op, ps0_raw(ofA), ps1_raw(ofA), ps0_raw(ofB), ps1_raw(ofB), c, c);
}

//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
cpu_op(ps_madds1)
{
	if (ps_check())
		return;
	u64 c = ps1_raw(ofC);
	ps_arith<PS_MADD>(op, ps0_raw(ofA), ps1_raw(ofA), ps0_raw(ofB), ps1_raw(ofB), c, c);
}

//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
PS_ARITH(ps_div, PS_DIV)
//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
PS_ARITH(ps_sub, PS_SUB)
//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
PS_ARITH(ps_add, PS_ADD)
//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
PS_ARITH(ps_mul, PS_MUL)
//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
PS_ARITH(ps_msub, PS_MSUB)
//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
PS_ARITH(ps_madd, PS_MADD)
//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
PS_ARITH(ps_nmsub, PS_NMSUB)
//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
PS_ARITH(ps_nmadd, PS_NMADD)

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

//estimates , the manual only guarantees the precision (1/4096) , we give 1/b , 1/sqrt(b) in double
//rounded to single (deterministic , within the bound) , hw uses a table so the low bits may differ
//fi/fr are cleared , as fres
static INLINE u64 ps_res_lane(u64 b, u32& x)
{
	if (ps_isnan(b))
	{
		if (ps_issnan(b))
			x |= FPSCR_VXSNAN;
		return ps_qnan(b);
	}
	if (!(b & ~PS_SIGN))
		x |= FPSCR_ZX;
	return f64_bits(ps_round_single(1.0 / bits_f64(b)));
}
static INLINE u64 ps_rsqrte_lane(u64 b, u32& x)
{
	if (ps_isnan(b))
	{
		if (ps_issnan(b))
			x |= FPSCR_VXSNAN;
		return ps_qnan(b);
	}
	if (!(b & ~PS_SIGN))
	{
		x |= FPSCR_ZX;
		return (b & PS_SIGN) | 0x7FF0000000000000ull;
	}
	if (b & PS_SIGN)
	{
		x |= FPSCR_VXSQRT;
		return PS_DNAN;
	}
	return f64_bits(ps_round_single(1.0 / sqrt(bits_f64(b))));
}

//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
cpu_op(ps_res)
{
	if (ps_check())
		return;
	u32 x = 0;
	u64 r0 = ps_res_lane(ps0_raw(ofB), x);
	u64 r1 = ps_res_lane(ps1_raw(ofB), x);
	ps_done(op, r0, r1, x);
}

//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
cpu_op(ps_rsqrte)
{
	if (ps_check())
		return;
	u32 x = 0;
	u64 r0 = ps_rsqrte_lane(ps0_raw(ofB), x);
	u64 r1 = ps_rsqrte_lane(ps1_raw(ofB), x);
	ps_done(op, r0, r1, x);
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
static INLINE void psq_load(u32 ea, u32 r, u32 w, u32 i)
{
	u32 g = GQR(i);
	u32 t = (g & GQR_LD_TYPE) >> GQR_LD_TYPE_SHIFT;
	u32 s = (g & GQR_LD_SCALE) >> GQR_LD_SCALE_SHIFT;
	u32 v0, v1;
	switch (psq_size(t))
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
}

//stores go through WriteMem* , so the gather pipe (0xCC008000) gets the whole pair
static INLINE void psq_store(u32 ea, u32 r, u32 w, u32 i)
{
	u32 g = GQR(i);
	u32 t = g & GQR_ST_TYPE;
	u32 s = (g & GQR_ST_SCALE) >> GQR_ST_SCALE_SHIFT;
	u32 q0 = psq_quant(ps0_raw(r), t, s);
	switch (psq_size(t))
	{
	case 1:
		if (w)
			WriteMem8(ea, (u8)q0);
		else
			WriteMem16(ea, (u16)((q0 << 8) | psq_quant(ps1_raw(r), t, s)));
		break;
	case 2:
		if (w)
			WriteMem16(ea, (u16)q0);
		else
			WriteMem32(ea, (q0 << 16) | psq_quant(ps1_raw(r), t, s));
		break;
	default:
		if (w)
			WriteMem32(ea, q0);
		else
			WriteMem64(ea, ((u64)q0 << 32) | psq_quant(ps1_raw(r), t, s));
		break;
	}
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
	psq_load(ra0 + psq_d, ofD, psq_w, psq_i);
}

//psq_lu 1 1 1 0 0 1 D A w i d12
//ra=0 is an invalid form , ra (r0) is used and updated
cpu_op(psq_lu)
{
	if (psq_check())
		return;
	u32 ea = ra + psq_d;
	psq_load(ea, ofD, psq_w, psq_i);
	ra = ea;
}

//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
cpu_op(psq_lx)
{
	if (ps_check())
		return;
	psq_load(ra0 + rb, ofD, psqx_w, psqx_i);
}

//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
cpu_op(psq_lux)
{
	if (ps_check())
		return;
	u32 ea = ra + rb;
	psq_load(ea, ofD, psqx_w, psqx_i);
	ra = ea;
}

//psq_st 1 1 1 1 0 0 S A w i d12
cpu_op(psq_st)
{
	if (psq_check())
		return;
	psq_store(ra0 + psq_d, ofS, psq_w, psq_i);
}

//psq_stu 1 1 1 1 0 1 S A w i d12
cpu_op(psq_stu)
{
	if (psq_check())
		return;
	u32 ea = ra + psq_d;
	psq_store(ea, ofS, psq_w, psq_i);
	ra = ea;
}

//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
cpu_op(psq_stx)
{
	if (ps_check())
		return;
	psq_store(ra0 + rb, ofS, psqx_w, psqx_i);
}

//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
cpu_op(psq_stux)
{
	if (ps_check())
		return;
	u32 ea = ra + rb;
	psq_store(ea, ofS, psqx_w, psqx_i);
	ra = ea;
}
