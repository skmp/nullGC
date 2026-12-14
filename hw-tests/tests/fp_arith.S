//scalar fp : double/single arithmetic , fpscr (fprf fr fi fx xx vx* zx ux) , rounding modes ,
//nan propagation , fused madd , compares , fctiw , fsel/fneg/fabs , mtfs*/mffs/mcrfs , fres/frsqrte bounds
//expected values from the pem/750cl fp chapters , checked on qemu-ppc -cpu 750 (oracle)
//fctiw/mffs high words are undefined in the manual , only the low word is checked here (see fp_gekko)
//ids : a double result checks the high word as id and the low word as id+1
//qemu 8.2 differs from the manual on a few points , those are masked here and checked in fp_gekko :
//fr is never set , fcmpo/fctiw invalid also write c/fprf , mtfsb1 doesn't set fx , fres(0) gives 1/2
#include "test.h"

	.data
	.balign 8
c_zero:	.long 0x00000000, 0x00000000
c_mzero:	.long 0x80000000, 0x00000000
c_one:	.long 0x3FF00000, 0x00000000
c_m1:	.long 0xBFF00000, 0x00000000
c_two:	.long 0x40000000, 0x00000000
c_m2:	.long 0xC0000000, 0x00000000
c_three:	.long 0x40080000, 0x00000000
c_half:	.long 0x3FE00000, 0x00000000
c_1p5:	.long 0x3FF80000, 0x00000000
c_2p25:	.long 0x40020000, 0x00000000
c_2p5:	.long 0x40040000, 0x00000000
c_m2p7:	.long 0xC0059999, 0x9999999A
c_m5:	.long 0xC0140000, 0x00000000
c_3e9:	.long 0x41E65A0B, 0xC0000000
c_m3e9:	.long 0xC1E65A0B, 0xC0000000
c_t60:	.long 0x3C300000, 0x00000000	//2^-60
c_mt60:	.long 0xBC300000, 0x00000000
c_t53:	.long 0x3CA02000, 0x00000000	//2^-53 + 2^-60
c_t30:	.long 0x3E100000, 0x00000000	//2^-30
c_t12:	.long 0x3F300000, 0x00000000	//2^-12
c_t11:	.long 0x3F400000, 0x00000000	//2^-11
c_ap:	.long 0x3FF00000, 0x00400000	//1 + 2^-30
c_am:	.long 0x3FEFFFFF, 0xFF800000	//1 - 2^-30
c_min:	.long 0x00100000, 0x00000000	//2^-1022
c_halfp:	.long 0x3FE00000, 0x00000001	//0.5 + 2^-53
c_max:	.long 0x7FEFFFFF, 0xFFFFFFFF
c_1e300:	.long 0x7E37E43C, 0x8800759C
c_inf:	.long 0x7FF00000, 0x00000000
c_minf:	.long 0xFFF00000, 0x00000000
c_snan:	.long 0x7FF40000, 0x00000000
c_qa:	.long 0x7FF80000, 0x00000AAA
c_qb:	.long 0xFFF80000, 0x00000BBB
c_qc:	.long 0x7FF80000, 0x0000CCC0
c_s24:	.long 0x3E700000, 0x00010000	//2^-24 + 2^-60
c_fs1:	.long 0x00000000, 0x000000F8	//mtfsf : ve oe ue ze xe
c_fs2:	.long 0x00000000, 0x60000000	//mtfsf : fex vx (not settable)
c_fs3:	.long 0x00000000, 0x81000000	//mtfsf : fx vxsnan

	.bss
	.balign 32
b_tmp:
	.space 32

	.macro LDC f, sym
	LI32 r3, \sym
	lfd \f, 0(r3)
	.endm

	.macro CHECKD idh, idl, f, hi, lo
	stfd \f, 0(r21)
	lwz r10, 0(r21)
	CHECK \idh, r10, \hi
	lwz r10, 4(r21)
	CHECK \idl, r10, \lo
	.endm

	.macro CHECKLO id, f, lo
	stfd \f, 0(r21)
	lwz r10, 4(r21)
	CHECK \id, r10, \lo
	.endm

	//fpscr
	.macro CHECKFS id, val
	mffs f31
	CHECKLO \id, f31, \val
	.endm

	.macro CHECKFSM id, mask, val
	mffs f31
	stfd f31, 0(r21)
	lwz r10, 4(r21)
	LI32 r11, \mask
	and r10, r10, r11
	CHECK \id, r10, \val
	.endm

	.macro FCLR
	mtfsf 0xFF, f30
	.endm

	TEST_BEGIN

	LI32 r21, b_tmp
	LDC f30, c_zero
	FCLR

	//fadd exact , fprf +normal
	LDC f2, c_1p5
	LDC f3, c_2p25
	fadd f1, f2, f3
	CHECKD 10, 11, f1, 0x400E0000, 0x00000000
	CHECKFS 12, 0x00004000

	//inexact , rounded down : fx xx fi
	FCLR
	LDC f2, c_one
	LDC f3, c_t60
	fadd f1, f2, f3
	CHECKD 13, 14, f1, 0x3FF00000, 0x00000000
	CHECKFS 15, 0x82024000

	//inexact , rounded up : fr
	FCLR
	LDC f3, c_t53
	fadd f1, f2, f3
	CHECKD 16, 17, f1, 0x3FF00000, 0x00000001
	CHECKFSM 18, 0xFFFBFFFF, 0x82024000

	//rn = toward zero
	FCLR
	mtfsfi 7, 1
	fadd f1, f2, f3
	CHECKD 20, 21, f1, 0x3FF00000, 0x00000000
	CHECKFS 22, 0x82024001

	//rn = +inf
	FCLR
	mtfsfi 7, 2
	LDC f3, c_t60
	fadd f1, f2, f3
	CHECKD 23, 24, f1, 0x3FF00000, 0x00000001
	CHECKFSM 25, 0xFFFBFFFF, 0x82024002

	//rn = -inf
	FCLR
	mtfsfi 7, 3
	LDC f2, c_m1
	LDC f3, c_mt60
	fadd f1, f2, f3
	CHECKD 26, 27, f1, 0xBFF00000, 0x00000001
	CHECKFSM 28, 0xFFFBFFFF, 0x82028003
	//x - x is -0 rounding to -inf
	FCLR
	mtfsfi 7, 3
	LDC f2, c_one
	fsub f1, f2, f2
	CHECKD 29, 30, f1, 0x80000000, 0x00000000
	CHECKFS 31, 0x00012003
	FCLR
	fsub f1, f2, f2
	CHECKD 32, 33, f1, 0x00000000, 0x00000000
	CHECKFS 34, 0x00002000

	//invalid ops -> default qnan , fprf qnan
	FCLR
	LDC f2, c_inf
	fsub. f1, f2, f2
	CHECK_CR 40, cr1, 0xA
	CHECKD 41, 42, f1, 0x7FF80000, 0x00000000
	CHECKFS 43, 0xA0811000
	FCLR
	LDC f2, c_one
	LDC f3, c_zero
	fdiv f1, f2, f3
	CHECKD 44, 45, f1, 0x7FF00000, 0x00000000
	CHECKFS 46, 0x84005000
	FCLR
	LDC f2, c_m1
	fdiv f1, f2, f3
	CHECKD 47, 48, f1, 0xFFF00000, 0x00000000
	FCLR
	fdiv f1, f3, f3
	CHECKD 49, 50, f1, 0x7FF80000, 0x00000000
	CHECKFS 51, 0xA0211000
	FCLR
	LDC f2, c_inf
	fdiv f1, f2, f2
	CHECKFS 52, 0xA0411000
	FCLR
	fmul f1, f2, f3
	CHECKFS 53, 0xA0111000
	FCLR
	LDC f2, c_snan
	LDC f3, c_one
	fmul f1, f2, f3
	CHECKD 54, 55, f1, 0x7FFC0000, 0x00000000
	CHECKFS 56, 0xA1011000
	//vx* stay set , vx/fx too
	LDC f2, c_inf
	fsub f1, f2, f2
	CHECKFS 57, 0xA1811000
	//inf arithmetic is exact
	FCLR
	LDC f3, c_one
	fadd f1, f2, f3
	CHECKD 58, 59, f1, 0x7FF00000, 0x00000000
	CHECKFS 60, 0x00005000

	//nan propagation : frA , frB , frC , quiet nans raise nothing , the sign is kept
	FCLR
	LDC f4, c_qa
	LDC f5, c_qb
	LDC f6, c_qc
	LDC f7, c_one
	fadd f1, f4, f5
	CHECKD 70, 71, f1, 0x7FF80000, 0x00000AAA
	CHECKFS 72, 0x00011000
	fsub f1, f7, f5
	CHECKD 73, 74, f1, 0xFFF80000, 0x00000BBB
	fmul f1, f7, f6
	CHECKD 75, 76, f1, 0x7FF80000, 0x0000CCC0
	fmadd f1, f7, f6, f5
	CHECKD 77, 78, f1, 0xFFF80000, 0x00000BBB
	fmadd f1, f4, f6, f5
	CHECKD 79, 80, f1, 0x7FF80000, 0x00000AAA
	fnmadd f1, f7, f7, f5
	CHECKD 81, 82, f1, 0xFFF80000, 0x00000BBB
	fnmsub f1, f7, f6, f7
	CHECKD 83, 84, f1, 0x7FF80000, 0x0000CCC0
	CHECKFS 85, 0x00011000

	//madd is fused : (1+2^-30)(1-2^-30) - 1 = -2^-60 exactly
	FCLR
	LDC f2, c_ap
	LDC f3, c_am
	LDC f4, c_m1
	LDC f5, c_one
	fmadd f1, f2, f3, f4
	CHECKD 90, 91, f1, 0xBC300000, 0x00000000
	CHECKFS 92, 0x00008000
	fmsub f1, f2, f3, f5
	CHECKD 93, 94, f1, 0xBC300000, 0x00000000
	LDC f2, c_two
	LDC f3, c_three
	fnmsub f1, f2, f3, f5
	CHECKD 95, 96, f1, 0xC0140000, 0x00000000
	fnmadd f1, f2, f3, f5
	CHECKD 97, 98, f1, 0xC01C0000, 0x00000000
	CHECKFS 99, 0x00008000

	//fsel : frA >= 0 ? frC : frB , -0 >= 0 , nan -> frB , no fpscr change
	FCLR
	LDC f2, c_two
	LDC f3, c_three
	LDC f4, c_mzero
	fsel f1, f4, f2, f3
	CHECKD 100, 101, f1, 0x40000000, 0x00000000
	LDC f4, c_m1
	fsel f1, f4, f2, f3
	CHECKD 102, 103, f1, 0x40080000, 0x00000000
	LDC f4, c_qa
	fsel f1, f4, f2, f3
	CHECKD 104, 105, f1, 0x40080000, 0x00000000
	LDC f4, c_one
	fsel f1, f4, f2, f3
	CHECKD 106, 107, f1, 0x40000000, 0x00000000

	//fneg/fabs/fnabs/fmr : sign bit only , nans too , no fpscr change
	LDC f4, c_qa
	fneg f1, f4
	CHECKD 110, 111, f1, 0xFFF80000, 0x00000AAA
	LDC f4, c_m2
	fabs f1, f4
	CHECKD 112, 113, f1, 0x40000000, 0x00000000
	fnabs f1, f1
	CHECKD 114, 115, f1, 0xC0000000, 0x00000000
	LDC f4, c_snan
	fmr f1, f4
	CHECKD 116, 117, f1, 0x7FF40000, 0x00000000
	fneg f1, f4
	CHECKD 118, 119, f1, 0xFFF40000, 0x00000000
	CHECKFS 120, 0x00000000

	//compares : crfD and fpcc
	FCLR
	LDC f2, c_one
	LDC f3, c_two
	fcmpu cr2, f2, f3
	CHECK_CR 130, cr2, 0x8
	CHECKFS 131, 0x00008000
	fcmpu cr3, f3, f2
	CHECK_CR 132, cr3, 0x4
	fcmpo cr4, f2, f2
	CHECK_CR 133, cr4, 0x2
	CHECKFS 134, 0x00002000
	LDC f4, c_zero
	LDC f5, c_mzero
	fcmpu cr5, f4, f5
	CHECK_CR 135, cr5, 0x2
	LDC f4, c_qa
	fcmpu cr6, f4, f2
	CHECK_CR 136, cr6, 0x1
	CHECKFS 137, 0x00001000
	fcmpo cr7, f2, f4
	CHECK_CR 138, cr7, 0x1
	CHECKFSM 139, 0xFFFEFFFF, 0xA0081000
	FCLR
	LDC f4, c_snan
	fcmpu cr2, f2, f4
	CHECK_CR 140, cr2, 0x1
	CHECKFS 141, 0xA1001000
	FCLR
	fcmpo cr2, f4, f2
	CHECKFSM 142, 0xFFFEFFFF, 0xA1081000
	LDC f4, c_minf
	fcmpu cr0, f4, f2
	CHECK_CR 143, cr0, 0x8

	//fctiw/fctiwz : low word , rn , saturation , nan , fprf untouched
	FCLR
	LDC f2, c_2p5
	fctiw f1, f2
	CHECKLO 150, f1, 2
	CHECKFS 151, 0x82020000
	FCLR
	mtfsfi 7, 2
	fctiw f1, f2
	CHECKLO 152, f1, 3
	CHECKFSM 153, 0xFFFBFFFF, 0x82020002
	FCLR
	fctiwz f1, f2
	CHECKLO 154, f1, 2
	LDC f2, c_m2p7
	fctiwz f1, f2
	CHECKLO 155, f1, 0xFFFFFFFE
	fctiw f1, f2
	CHECKLO 156, f1, 0xFFFFFFFD
	CHECKFSM 157, 0xFFFBFFFF, 0x82020000
	FCLR
	LDC f2, c_m5
	fctiw f1, f2
	CHECKLO 158, f1, 0xFFFFFFFB
	CHECKFS 159, 0x00000000
	LDC f2, c_3e9
	fctiw f1, f2
	CHECKLO 160, f1, 0x7FFFFFFF
	CHECKFSM 161, 0xFFFE0FFF, 0xA0000100
	FCLR
	LDC f2, c_m3e9
	fctiwz f1, f2
	CHECKLO 162, f1, 0x80000000
	CHECKFSM 163, 0xFFFE0FFF, 0xA0000100
	FCLR
	LDC f2, c_qa
	fctiw f1, f2
	CHECKLO 164, f1, 0x80000000
	CHECKFSM 165, 0xFFFE0FFF, 0xA0000100
	FCLR
	LDC f2, c_snan
	fctiwz f1, f2
	CHECKLO 166, f1, 0x80000000
	CHECKFSM 167, 0xFFFE0FFF, 0xA1000100
	FCLR
	LDC f2, c_inf
	fctiw f1, f2
	CHECKLO 168, f1, 0x7FFFFFFF

	//mtfsf/mtfsfi/mtfsb0/mtfsb1/mcrfs
	FCLR
	LDC f2, c_fs1
	mtfsf 0xFF, f2
	CHECKFS 180, 0x000000F8
	FCLR
	LDC f2, c_fs2
	mtfsf 0xFF, f2
	CHECKFS 181, 0x00000000
	LDC f2, c_fs3
	mtfsf 0x80, f2
	CHECKFS 182, 0x80000000
	mtfsf 0x40, f2
	CHECKFS 183, 0xA1000000
	//mtfsf doesn't set fx by itself
	FCLR
	mtfsf 0x40, f2
	CHECKFS 184, 0x21000000
	//mtfsb1 of an exception bit sets fx
	FCLR
	mtfsb1 3
	CHECKFSM 185, 0x7FFFFFFF, 0x10000000
	mtfsb0 0
	CHECKFS 186, 0x10000000
	FCLR
	mtfsb1 2
	CHECKFS 187, 0x00000000
	mtfsb1 31
	CHECKFS 188, 0x00000001
	mtfsb1 24
	CHECKFS 189, 0x00000081
	mtfsb0 24
	mtfsb0 31
	CHECKFS 190, 0x00000000
	mtfsfi 0, 0xF
	CHECKFS 191, 0x90000000
	//mcrfs copies a field , then clears its exception bits
	mcrfs cr3, 0
	CHECK_CR 192, cr3, 0x9
	CHECKFS 193, 0x00000000
	LDC f2, c_inf
	fsub f1, f2, f2
	mcrfs cr4, 2
	CHECK_CR 194, cr4, 0x8
	CHECKFS 195, 0x80011000
	mcrfs cr5, 4
	CHECK_CR 196, cr5, 0x1
	CHECKFS 197, 0x80011000
	mcrfs cr6, 0
	CHECK_CR 198, cr6, 0x8
	CHECKFS 199, 0x00011000
	mtfsfi 7, 0

	//rc=1 : cr1 <- fx fex vx ox
	FCLR
	LDC f2, c_one
	LDC f3, c_t60
	fadd. f1, f2, f3
	CHECK_CR 200, cr1, 0x8
	FCLR
	fmr. f1, f2
	CHECK_CR 201, cr1, 0x0
	mtfsfi 0, 0x9
	fabs. f1, f2
	CHECK_CR 202, cr1, 0x9
	FCLR
	mtfsfi. 0, 0x1
	CHECK_CR 203, cr1, 0x1
	FCLR
	mffs. f1
	CHECK_CR 204, cr1, 0x0

	//fprf classes , denormals , underflow , overflow
	FCLR
	LDC f2, c_min
	LDC f3, c_half
	fmul f1, f2, f3
	CHECKD 210, 211, f1, 0x00080000, 0x00000000
	CHECKFS 212, 0x00014000
	//tiny and inexact : ux (a tie , to even)
	FCLR
	LDC f3, c_halfp
	fmul f1, f2, f3
	CHECKD 213, 214, f1, 0x00080000, 0x00000000
	CHECKFS 215, 0x8A034000
	FCLR
	fneg f2, f2
	fmul f1, f2, f3
	CHECKD 216, 217, f1, 0x80080000, 0x00000000
	CHECKFS 218, 0x8A038000
	FCLR
	LDC f2, c_one
	LDC f3, c_m1
	fadd f1, f2, f3
	CHECKFS 219, 0x00002000
	FCLR
	LDC f2, c_mzero
	fmul f1, f2, f3
	CHECKD 220, 221, f1, 0x00000000, 0x00000000
	fmul f1, f2, f2
	CHECKFS 222, 0x00002000
	LDC f3, c_one
	fmul f1, f2, f3
	CHECKFS 223, 0x00012000
	//overflow : inf (rn) , ox xx fi (fr unchecked)
	FCLR
	LDC f2, c_max
	LDC f3, c_two
	fmul f1, f2, f3
	CHECKD 224, 225, f1, 0x7FF00000, 0x00000000
	CHECKFSM 226, 0xFFFBFFFF, 0x92025000
	//rn = zero : max
	FCLR
	mtfsfi 7, 1
	fmul f1, f2, f3
	CHECKD 227, 228, f1, 0x7FEFFFFF, 0xFFFFFFFF
	CHECKFSM 229, 0xFFFBFFFF, 0x92024001

	//singles , computed exactly then rounded once to single
	FCLR
	LDC f2, c_one
	LDC f3, c_t30
	fadds f1, f2, f3
	CHECKD 240, 241, f1, 0x3FF00000, 0x00000000
	CHECKFS 242, 0x82024000
	FCLR
	LDC f3, c_three
	fdivs f1, f2, f3
	CHECKD 243, 244, f1, 0x3FD55555, 0x60000000
	CHECKFSM 245, 0xFFFBFFFF, 0x82024000
	FCLR
	LDC f2, c_1p5
	fmuls f1, f2, f2
	CHECKD 246, 247, f1, 0x40020000, 0x00000000
	CHECKFS 248, 0x00004000
	LDC f2, c_two
	LDC f4, c_one
	fmadds f1, f2, f3, f4
	CHECKD 249, 250, f1, 0x401C0000, 0x00000000
	fmsubs f1, f2, f3, f4
	CHECKD 251, 252, f1, 0x40140000, 0x00000000
	fnmadds f1, f2, f3, f4
	CHECKD 253, 254, f1, 0xC01C0000, 0x00000000
	fnmsubs f1, f2, f3, f4
	CHECKD 255, 256, f1, 0xC0140000, 0x00000000
	fsubs f1, f4, f2
	CHECKD 257, 258, f1, 0xBFF00000, 0x00000000
	CHECKFS 259, 0x00008000
	//1 + (2^-24 + 2^-60) : once to single rounds up , double then single would tie to 1.0
	FCLR
	LDC f3, c_s24
	fadds f1, f4, f3
	CHECKD 260, 261, f1, 0x3FF00000, 0x20000000
	CHECKFSM 262, 0xFFFBFFFF, 0x82024000
	//frsp
	FCLR
	LDC f2, c_one
	LDC f3, c_three
	fdiv f5, f2, f3
	FCLR
	frsp f1, f5
	CHECKD 263, 264, f1, 0x3FD55555, 0x60000000
	CHECKFSM 265, 0xFFFBFFFF, 0x82024000
	FCLR
	LDC f2, c_1e300
	frsp f1, f2
	CHECKD 266, 267, f1, 0x7FF00000, 0x00000000
	CHECKFSM 268, 0xFFFBFFFF, 0x92025000
	FCLR
	LDC f2, c_snan
	frsp f1, f2
	CHECKD 269, 270, f1, 0x7FFC0000, 0x00000000
	CHECKFS 271, 0xA1011000
	FCLR
	LDC f2, c_qa
	fadds f1, f2, f2
	CHECKD 272, 273, f1, 0x7FF80000, 0x00000000

	//fres/frsqrte : the manual guarantees 1/4096 , check the bound , and the specials (fr/fi undefined)
	FCLR
	LDC f2, c_three
	LDC f4, c_one
	LDC f5, c_t12
	fres f1, f2
	fmsub f6, f1, f2, f4
	fabs f6, f6
	fcmpu cr2, f6, f5
	CHECK_CR 280, cr2, 0x8
	LDC f2, c_two
	frsqrte f1, f2
	fmul f6, f1, f1
	fmsub f6, f6, f2, f4
	fabs f6, f6
	LDC f5, c_t11
	fcmpu cr2, f6, f5
	CHECK_CR 281, cr2, 0x8
	FCLR
	LDC f2, c_mzero
	frsqrte f1, f2
	CHECKD 285, 286, f1, 0xFFF00000, 0x00000000
	CHECKFSM 287, 0xFFF9FFFF, 0x84009000
	FCLR
	LDC f2, c_inf
	fres f1, f2
	CHECKD 288, 289, f1, 0x00000000, 0x00000000
	frsqrte f1, f2
	CHECKD 290, 291, f1, 0x00000000, 0x00000000
	CHECKFSM 292, 0xFFF9FFFF, 0x00002000
	FCLR
	LDC f2, c_m1
	frsqrte f1, f2
	CHECKD 293, 294, f1, 0x7FF80000, 0x00000000
	CHECKFSM 295, 0xFFF9FFFF, 0xA0011200
	FCLR
	LDC f2, c_snan
	frsqrte f1, f2
	CHECKD 296, 297, f1, 0x7FFC0000, 0x00000000
	CHECKFSM 298, 0xFFF9FFFF, 0xA1011000

	FCLR
	TEST_END
