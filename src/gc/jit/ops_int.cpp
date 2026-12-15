//evals of the integer M ops (ops_int.def) , the canonical semantics (design sec. 4) : ev_<op>(r , a , aux)
//a[] are the operands zero extended to their row types , r[] is masked to the result types by the caller
//written apart from the interpreter (cpu_ops_int.cpp) on purpose , the op fuzz checks one against the other
#include "nir.h"

#define A32(i) ((u32)a[i])
#define S32(i) ((s32)(u32)a[i])

void ev_sub(u64* r, const u64* a, u32 aux)
{
	r[0] = A32(0) - A32(1);
}
void ev_neg(u64* r, const u64* a, u32 aux)
{
	r[0] = 0u - A32(0);
}
//'*' typed , the caller masks to the node's type
void ev_and(u64* r, const u64* a, u32 aux)
{
	r[0] = a[0] & a[1];
}
void ev_or(u64* r, const u64* a, u32 aux)
{
	r[0] = a[0] | a[1];
}
void ev_xor(u64* r, const u64* a, u32 aux)
{
	r[0] = a[0] ^ a[1];
}
void ev_andc(u64* r, const u64* a, u32 aux)
{
	r[0] = a[0] & ~a[1];
}
void ev_orc(u64* r, const u64* a, u32 aux)
{
	r[0] = a[0] | ~a[1];
}
void ev_nand(u64* r, const u64* a, u32 aux)
{
	r[0] = ~(a[0] & a[1]);
}
void ev_nor(u64* r, const u64* a, u32 aux)
{
	r[0] = ~(a[0] | a[1]);
}
void ev_eqv(u64* r, const u64* a, u32 aux)
{
	r[0] = ~(a[0] ^ a[1]);
}
void ev_not(u64* r, const u64* a, u32 aux)
{
	r[0] = ~a[0];
}

void ev_mul(u64* r, const u64* a, u32 aux)
{
	r[0] = A32(0) * A32(1);
}
void ev_mulhs(u64* r, const u64* a, u32 aux)
{
	r[0] = (u64)((s64)S32(0) * S32(1)) >> 32;
}
void ev_mulhu(u64* r, const u64* a, u32 aux)
{
	r[0] = ((u64)A32(0) * A32(1)) >> 32;
}
void ev_mulov(u64* r, const u64* a, u32 aux)
{
	s64 p = (s64)S32(0) * S32(1);
	r[0] = p < INT32_MIN || p > INT32_MAX;
}
static INLINE bool divs_bad(s32 x, s32 y)
{
	return y == 0 || (x == INT32_MIN && y == -1);
}
void ev_divs(u64* r, const u64* a, u32 aux)
{
	s32 x = S32(0), y = S32(1);
	r[0] = divs_bad(x, y) ? (u32)(x >> 31) : (u32)(x / y);
}
void ev_divu(u64* r, const u64* a, u32 aux)
{
	r[0] = A32(1) ? A32(0) / A32(1) : 0;
}
void ev_divsov(u64* r, const u64* a, u32 aux)
{
	r[0] = divs_bad(S32(0), S32(1));
}
void ev_clz(u64* r, const u64* a, u32 aux)
{
	u32 x = A32(0), n = 0;
	if (!x)
		n = 32;
	else
		while (!(x & 0x80000000))
		{
			x <<= 1;
			n++;
		}
	r[0] = n;
}
void ev_sext8(u64* r, const u64* a, u32 aux)
{
	r[0] = (u32)(s32)(s8)(u8)a[0];
}
void ev_sext16(u64* r, const u64* a, u32 aux)
{
	r[0] = (u32)(s32)(s16)(u16)a[0];
}

static INLINE u32 rol32(u32 x, u32 n)
{
	n &= 31;
	return n ? (x << n) | (x >> (32 - n)) : x;
}
void ev_rotl(u64* r, const u64* a, u32 aux)
{
	r[0] = rol32(A32(0), A32(1));
}
void ev_rotlmask(u64* r, const u64* a, u32 aux)
{
	r[0] = rol32(A32(0), A32(1)) & aux;
}
void ev_rotlmi(u64* r, const u64* a, u32 aux)
{
	r[0] = (rol32(A32(0), A32(1)) & aux) | (A32(2) & ~aux);
}
void ev_slw(u64* r, const u64* a, u32 aux)
{
	u32 n = A32(1) & 63;
	r[0] = n < 32 ? A32(0) << n : 0;
}
void ev_srw(u64* r, const u64* a, u32 aux)
{
	u32 n = A32(1) & 63;
	r[0] = n < 32 ? A32(0) >> n : 0;
}
void ev_sraw(u64* r, const u64* a, u32 aux)
{
	u32 n = A32(1) & 63;
	r[0] = (u32)(S32(0) >> (n < 32 ? n : 31));
}
void ev_sar_ca(u64* r, const u64* a, u32 aux)
{
	u32 n = A32(1) & 63, x = A32(0);
	//the bits shifted out , all of them for 32..63
	u32 out = n < 32 ? x & (u32)((1ull << n) - 1) : x;
	r[0] = (x >> 31) && out;
}

void ev_addc(u64* r, const u64* a, u32 aux)
{
	u64 s = (u64)A32(0) + A32(1);
	r[0] = (u32)s;
	r[1] = s >> 32;
}
void ev_adde(u64* r, const u64* a, u32 aux)
{
	u64 s = (u64)A32(0) + A32(1) + (a[2] & 1);
	r[0] = (u32)s;
	r[1] = s >> 32;
}
void ev_subfc(u64* r, const u64* a, u32 aux)
{
	r[0] = A32(1) - A32(0);
	r[1] = A32(1) >= A32(0);
}
void ev_subfe(u64* r, const u64* a, u32 aux)
{
	u64 s = (u64)(u32)~A32(0) + A32(1) + (a[2] & 1);
	r[0] = (u32)s;
	r[1] = s >> 32;
}
void ev_ovadd(u64* r, const u64* a, u32 aux)
{
	u32 x = A32(0), y = A32(1), s = A32(2);
	r[0] = ((x ^ s) & (y ^ s)) >> 31;
}

//cr4 : lt 8 gt 4 eq 2 so 1
static INLINE u64 cr4_of(bool lt, bool gt, u64 so)
{
	u64 r = lt ? 8 : 2;
	if (gt)
		r = 4;
	return r | (so & 1);
}
void ev_cmp4s(u64* r, const u64* a, u32 aux)
{
	r[0] = cr4_of(S32(0) < S32(1), S32(0) > S32(1), a[2]);
}
void ev_cmp4u(u64* r, const u64* a, u32 aux)
{
	r[0] = cr4_of(A32(0) < A32(1), A32(0) > A32(1), a[2]);
}
