//paired singles arithmetic, moves, compares, estimates
//ngc-no-oracle
//qemu's 750 has no paired singles, the expected values come from the gekko manual's ps_* definitions:
//every lane is computed and rounded to single (round to nearest), madd forms are fused (one rounding),
//nan results are the first nan of a, b, c quieted, else the default qnan 0x7FC00000 (nmadd/nmsub don't
//negate nans), fpscr follows the PEM rules for the scalar ops with fprf from the ps0 result
//ps_res/ps_rsqrte are only checked against the manual's 1/4096 precision bound and the special cases
//f0 = (0.0, 0.0) and clears the fpscr (mtfsf), fpscr checks follow inexact cases only where both lanes
//round the same way (xx sticky, fi/fr of the last op, so the lane they come from doesn't matter)
//values are checked through psq_st (gqr0 = f32, w=0): ps0 at 0(r31), ps1 at 4(r31)
#include "test.h"
	.machine "750cl"

	//check both lanes of a fpr as f32 bits
	.macro CHECK_PS id, fr, v0, v1
	psq_st \fr, 0(r31), 0, 0
	lwz r30, 0(r31)
	CHECK \id, r30, \v0
	lwz r30, 4(r31)
	CHECK \id+1, r30, \v1
	.endm

	//ps0 as raw double bits (stfd)
	.macro CHECK_D id, fr, hi, lo
	stfd \fr, 0(r31)
	lwz r30, 0(r31)
	CHECK \id, r30, \hi
	lwz r30, 4(r31)
	CHECK \id+1, r30, \lo
	.endm

	//fpscr (mffs, low word)
	.macro CHECK_FPSCR id, val
	mffs f31
	stfd f31, 0(r31)
	lwz r30, 4(r31)
	CHECK \id, r30, \val
	.endm

	.macro CLR_FPSCR
	mtfsf 0xFF, f0
	.endm

	//pair at 8*idx in d_pairs
	.macro LDP fr, idx
	psq_l \fr, (\idx)*8(r20), 0, 0
	.endm

	.data
	.balign 32
d_pairs:
	.long 0x3FC00000, 0xC0000000	//0  A  ( 1.5, -2.0)
	.long 0x3E800000, 0x40400000	//1  B  ( 0.25, 3.0)
	.long 0x40000000, 0xBF000000	//2  C  ( 2.0, -0.5)
	.long 0x3F800000, 0x3F800000	//3  one
	.long 0x33820000, 0x33800000	//4  (2^-24+2^-30, 2^-24)
	.long 0x3F800000, 0x40000000	//5  (1.0, 2.0)
	.long 0x40400000, 0x40400000	//6  (3.0, 3.0)
	.long 0x3F800800, 0x3F800800	//7  1+2^-12
	.long 0xBF800000, 0xBF800000	//8  -1
	.long 0x7FC12345, 0x7F812345	//9  (qnan, snan)
	.long 0x7F800000, 0xFF800000	//10 (inf, -inf)
	.long 0x80000000, 0xBF800000	//11 (-0.0, -1.0)
	.long 0x7FC00001, 0x00000000	//12 (qnan, 0.0)
	.long 0x40000000, 0xC0400000	//13 (2.0, -3.0)
	.long 0x40800000, 0x41200000	//14 (4.0, 10.0)
	.long 0x3A000000, 0x3A000000	//15 2^-11
	.long 0x3A800000, 0x3A800000	//16 2^-10
	.long 0x00000000, 0x7F800000	//17 (0.0, inf)
	.long 0x80000000, 0xC0800000	//18 (-0.0, -4.0)
	.long 0x21800000, 0xA1800000	//19 (2^-60, -2^-60)
d_zero:
	.long 0, 0

	.bss
	.balign 32
b_buf:
	.space 32

	TEST_BEGIN

	//hid2 pse+lsqe, msr fp, gqr0 = f32/f32, fpscr = 0
	mfspr r3, 920
	oris r3, r3, 0xA000
	mtspr 920, r3
	mfmsr r3
	ori r3, r3, 0x2000
	mtmsr r3
	isync
	li r3, 0
	mtspr 912, r3
	LI32 r20, d_pairs
	LI32 r31, b_buf
	LI32 r3, d_zero
	psq_l f0, 0(r3), 0, 0
	CLR_FPSCR

	LDP f1, 0
	LDP f2, 1
	LDP f3, 2
	LDP f4, 3

	//psq_l/psq_st f32 round trip
	CHECK_PS 1, f1, 0x3FC00000, 0xC0000000

	ps_add f10, f1, f2
	CHECK_PS 3, f10, 0x3FE00000, 0x3F800000
	ps_sub f10, f1, f2
	CHECK_PS 5, f10, 0x3FA00000, 0xC0A00000
	ps_mul f10, f1, f3
	CHECK_PS 7, f10, 0x40400000, 0x3F800000
	ps_div f10, f1, f3
	CHECK_PS 9, f10, 0x3F400000, 0x40800000
	//frD, frA, frC, frB : a*c +- b
	ps_madd f10, f1, f3, f2
	CHECK_PS 11, f10, 0x40500000, 0x40800000
	ps_msub f10, f1, f3, f2
	CHECK_PS 13, f10, 0x40300000, 0xC0000000
	ps_nmadd f10, f1, f3, f2
	CHECK_PS 15, f10, 0xC0500000, 0xC0800000
	ps_nmsub f10, f1, f3, f2
	CHECK_PS 17, f10, 0xC0300000, 0x40000000

	//scalar lane forms
	ps_muls0 f10, f1, f3
	CHECK_PS 19, f10, 0x40400000, 0xC0800000
	ps_muls1 f10, f1, f3
	CHECK_PS 21, f10, 0xBF400000, 0x3F800000
	ps_madds0 f10, f1, f3, f2
	CHECK_PS 23, f10, 0x40500000, 0xBF800000
	ps_madds1 f10, f1, f3, f2
	CHECK_PS 25, f10, 0xBF000000, 0x40800000
	//sum0: a0+b1, c1 ; sum1: c0, a0+b1
	ps_sum0 f10, f1, f3, f2
	CHECK_PS 27, f10, 0x40900000, 0xBF000000
	ps_sum1 f10, f1, f3, f2
	CHECK_PS 29, f10, 0x40000000, 0x40900000

	//merges
	ps_merge00 f10, f1, f2
	CHECK_PS 31, f10, 0x3FC00000, 0x3E800000
	ps_merge01 f10, f1, f2
	CHECK_PS 33, f10, 0x3FC00000, 0x40400000
	ps_merge10 f10, f1, f2
	CHECK_PS 35, f10, 0xC0000000, 0x3E800000
	ps_merge11 f10, f1, f2
	CHECK_PS 37, f10, 0xC0000000, 0x40400000
	//merge into a source
	ps_mr f11, f1
	ps_merge10 f11, f11, f11
	CHECK_PS 39, f11, 0xC0000000, 0x3FC00000

	//sign ops, raw bits (an snan stays an snan)
	ps_neg f10, f1
	CHECK_PS 41, f10, 0xBFC00000, 0x40000000
	ps_abs f10, f1
	CHECK_PS 43, f10, 0x3FC00000, 0x40000000
	ps_nabs f10, f1
	CHECK_PS 45, f10, 0xBFC00000, 0xC0000000
	ps_mr f10, f2
	CHECK_PS 47, f10, 0x3E800000, 0x40400000
	LDP f12, 9
	ps_neg f10, f12
	CHECK_PS 49, f10, 0xFFC12345, 0xFF812345

	//sel: a >= 0 (-0.0 too) ? c : b , nan -> b
	LDP f12, 11
	ps_sel f10, f12, f3, f2
	CHECK_PS 51, f10, 0x40000000, 0x40400000
	LDP f12, 12
	ps_sel f10, f12, f3, f2
	CHECK_PS 53, f10, 0x3E800000, 0xBF000000

	//single rounding: 1+2^-24+2^-30 -> 1+2^-23 , 1+2^-24 ties to even -> 1.0
	LDP f12, 4
	ps_add f10, f12, f4
	CHECK_PS 55, f10, 0x3F800001, 0x3F800000
	//kept as a double, exactly the single value
	CHECK_D 57, f10, 0x3FF00000, 0x20000000
	LDP f12, 5
	LDP f13, 6
	ps_div f10, f12, f13
	CHECK_PS 59, f10, 0x3EAAAAAB, 0x3F2AAAAB
	CHECK_D 61, f10, 0x3FD55555, 0x60000000
	//both lanes rounded up : fx xx fi fr , fprf +normal
	CHECK_FPSCR 102, 0x82064000
	//fused: (1+2^-12)^2-1 = 2^-11+2^-24 , a rounded product would give 2^-11
	LDP f12, 7
	LDP f13, 8
	ps_madd f10, f12, f12, f13
	CHECK_PS 63, f10, 0x3A000400, 0x3A000400
	//exact , fi/fr cleared , xx stays
	CHECK_FPSCR 103, 0x82004000

	//nan propagation, snan quieted, vxsnan
	LDP f12, 9
	ps_add f10, f12, f4
	CHECK_PS 65, f10, 0x7FC12345, 0x7FC12345
	//fx vx vxsnan (xx from the inexact ops above), fprf qnan
	CHECK_FPSCR 67, 0xA3011000
	CLR_FPSCR
	//inf - inf : default qnan , vxisi , cr1 = fx vx
	LDP f12, 10
	ps_sub. f10, f12, f12
	CHECK_CR 68, cr1, 0xA
	CHECK_PS 69, f10, 0x7FC00000, 0x7FC00000
	CHECK_FPSCR 71, 0xA0811000
	CLR_FPSCR
	//nmadd keeps the nan sign
	LDP f12, 12
	ps_nmadd f10, f12, f4, f4
	CHECK_PS 72, f10, 0x7FC00001, 0xBF800000
	//rc=1, no exception : cr1 = 0
	ps_add. f10, f1, f2
	CHECK_CR 74, cr1, 0
	//fprf of a positive normal
	CHECK_FPSCR 75, 0x00004000

	//compares, cr field + fpcc
	ps_cmpu0 cr2, f1, f2
	CHECK_CR 76, cr2, 4
	ps_cmpu1 cr3, f1, f2
	CHECK_CR 77, cr3, 8
	ps_cmpo0 cr4, f1, f1
	CHECK_CR 78, cr4, 2
	CHECK_FPSCR 79, 0x00002000
	LDP f12, 12
	ps_cmpu0 cr5, f12, f4
	CHECK_CR 80, cr5, 1
	//cmpu w/ a qnan raises nothing
	CHECK_FPSCR 81, 0x00001000
	//cmpo w/ a qnan : vxvc
	ps_cmpo0 cr6, f12, f4
	CHECK_CR 82, cr6, 1
	CHECK_FPSCR 83, 0xA0081000
	CLR_FPSCR
	//lane 1 of (qnan, 0.0) is ordered
	ps_cmpo1 cr7, f12, f4
	CHECK_CR 84, cr7, 8
	CHECK_FPSCR 85, 0x00008000
	CLR_FPSCR

	//estimates: |res(b)*b - 1| < 2^-11 , |rsqrte(b)^2*b - 1| < 2^-10 (manual: 1/4096)
	LDP f12, 13
	LDP f13, 15
	ps_res f10, f12
	ps_msub f11, f10, f12, f4
	ps_abs f11, f11
	ps_cmpo0 cr2, f11, f13
	CHECK_CR 86, cr2, 8
	ps_cmpo1 cr3, f11, f13
	CHECK_CR 87, cr3, 8
	//sign of the estimate
	ps_cmpo1 cr4, f10, f0
	CHECK_CR 88, cr4, 8
	LDP f12, 14
	LDP f13, 16
	ps_rsqrte f10, f12
	ps_mul f11, f10, f10
	ps_msub f11, f11, f12, f4
	ps_abs f11, f11
	ps_cmpo0 cr2, f11, f13
	CHECK_CR 89, cr2, 8
	ps_cmpo1 cr3, f11, f13
	CHECK_CR 90, cr3, 8
	ps_cmpo0 cr4, f10, f0
	CHECK_CR 91, cr4, 4
	CLR_FPSCR

	//special cases: res(+0) = +inf zx , res(+inf) = +0
	LDP f12, 17
	ps_res f10, f12
	CHECK_PS 92, f10, 0x7F800000, 0x00000000
	CHECK_FPSCR 94, 0x84005000
	CLR_FPSCR
	//rsqrte(-0) = -inf zx , rsqrte(-4) = qnan vxsqrt
	LDP f12, 18
	ps_rsqrte f10, f12
	CHECK_PS 95, f10, 0xFF800000, 0x7FC00000
	CHECK_FPSCR 97, 0xA4009200
	CLR_FPSCR

	//fused + one rounding to single : (1+2^-12)^2 +- 2^-60 = 1+2^-11+2^-24 +- 2^-60 , just off the single
	//halfway point , rounds up for + and down for - (a double then single rounding gives 0x3F801000 both)
	//inexact , the fpscr is cleared after
	LDP f12, 7
	LDP f13, 19
	ps_madd f10, f12, f12, f13
	CHECK_PS 98, f10, 0x3F801001, 0x3F801000
	ps_msub f10, f12, f12, f13
	CHECK_PS 100, f10, 0x3F801000, 0x3F801001
	CLR_FPSCR

	//madd 0 * inf + qnan : the nan frB is the result , vximz is still raised (pem , as fmadd)
	//lane 1 : inf * -inf + 0 = -inf
	LDP f12, 17
	LDP f13, 10
	LDP f14, 12
	ps_madd f10, f12, f13, f14
	CHECK_PS 104, f10, 0x7FC00001, 0xFF800000
	CHECK_FPSCR 106, 0xA0111000
	CLR_FPSCR

	TEST_END
