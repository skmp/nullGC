//scalar fp , gekko/manual behaviour qemu's 750 model doesn't have (see fp_arith for the rest)
//ngc-no-oracle
//fr (pem : the fraction was incremented , i.e. rounded away from zero) , fcmpo/fctiw invalid keep c/fprf ,
//mtfsb1 sets fx (pem : every fp op but mtfsf/mtfsfi sets fx when an exception bit goes 0 -> 1) ,
//fres(0) = inf (750cl fres table) , f32 denormal fprf for single results (fprf is for the target format)
//hw observed , not in the manual : fctiw/mffs high word 0xFFF80000 (| 1 when fctiw gives 0 for a negative) ,
//fctiw doesn't change fprf , single multiplies round frC to 25 significant bits (half up) before multiplying
//also msr[fp]=0 -> fp unavailable (0x800) , the handler turns fp on and returns to the faulting op
//ids : a double result checks the high word as id and the low word as id+1
#include "test.h"

	.data
	.balign 8
c_zero:	.long 0x00000000, 0x00000000
c_mzero:	.long 0x80000000, 0x00000000
c_one:	.long 0x3FF00000, 0x00000000
c_m1:	.long 0xBFF00000, 0x00000000
c_two:	.long 0x40000000, 0x00000000
c_three:	.long 0x40080000, 0x00000000
c_half:	.long 0x3FE00000, 0x00000000
c_2p5:	.long 0x40040000, 0x00000000
c_m0p3:	.long 0xBFD33333, 0x33333333
c_3e9:	.long 0x41E65A0B, 0xC0000000
c_t60:	.long 0x3C300000, 0x00000000	//2^-60
c_mt60:	.long 0xBC300000, 0x00000000
c_t53:	.long 0x3CA02000, 0x00000000	//2^-53 + 2^-60
c_s24:	.long 0x3E700000, 0x00010000	//2^-24 + 2^-60
c_min:	.long 0x00100000, 0x00000000	//2^-1022
c_smin:	.long 0x38100000, 0x00000000	//2^-126
c_sminp:	.long 0x38100000, 0x20000000	//2^-126 (1 + 2^-23)
c_c26:	.long 0x3FF00000, 0x14000000	//1 + 2^-24 + 2^-26
c_qa:	.long 0x7FF80000, 0x00000AAA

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

	.macro CHECKFS id, val
	mffs f31
	stfd f31, 0(r21)
	lwz r10, 4(r21)
	CHECK \id, r10, \val
	.endm

	.macro FCLR
	mtfsf 0xFF, f30
	.endm

	TEST_BEGIN

	LI32 r21, b_tmp
	LDC f30, c_zero
	FCLR

	//fr
	LDC f2, c_one
	LDC f3, c_t53
	fadd f1, f2, f3
	CHECKFS 10, 0x82064000
	FCLR
	LDC f3, c_t60
	fadd f1, f2, f3
	CHECKFS 11, 0x82024000
	FCLR
	mtfsfi 7, 2
	fadd f1, f2, f3
	CHECKFS 12, 0x82064002
	FCLR
	mtfsfi 7, 3
	LDC f2, c_m1
	LDC f3, c_mt60
	fadd f1, f2, f3
	CHECKFS 13, 0x82068003
	FCLR
	mtfsfi 7, 2
	fadd f1, f2, f3
	CHECKFS 14, 0x82028002
	FCLR
	LDC f2, c_2p5
	mtfsfi 7, 2
	fctiw f1, f2
	CHECKFS 15, 0x82060002
	FCLR
	LDC f2, c_one
	LDC f3, c_three
	fdivs f1, f2, f3
	CHECKFS 16, 0x82064000
	FCLR
	LDC f3, c_s24
	fadds f1, f2, f3
	CHECKD 17, 18, f1, 0x3FF00000, 0x20000000
	CHECKFS 19, 0x82064000
	FCLR
	LDC f3, c_three
	fdiv f5, f2, f3
	FCLR
	frsp f1, f5
	CHECKFS 20, 0x82064000

	//fcmpo w/ a nan : fpcc = fu , c kept
	FCLR
	LDC f4, c_qa
	fcmpo cr2, f2, f4
	CHECKFS 30, 0xA0081000
	FCLR
	LDC f5, c_min
	LDC f6, c_half
	fmul f1, f5, f6
	fcmpo cr2, f2, f4
	CHECKFS 31, 0xA0091000

	//fctiw invalid : fprf kept
	FCLR
	LDC f3, c_3e9
	fctiw f1, f3
	CHECKFS 32, 0xA0000100
	fmul f1, f5, f6
	fctiw f1, f3
	CHECKFS 33, 0xA0014100

	//mtfsb1 sets fx
	FCLR
	mtfsb1 3
	CHECKFS 34, 0x90000000
	mtfsb1 6
	CHECKFS 35, 0x92000000
	FCLR
	mtfsb1 3
	fabs. f1, f2
	CHECK_CR 36, cr1, 0x9

	//fres(+-0) = +-inf , zx
	FCLR
	LDC f2, c_zero
	fres f1, f2
	CHECKD 40, 41, f1, 0x7FF00000, 0x00000000
	CHECKFS 42, 0x84005000
	FCLR
	LDC f2, c_mzero
	fres f1, f2
	CHECKD 43, 44, f1, 0xFFF00000, 0x00000000
	CHECKFS 45, 0x84009000

	//high words
	FCLR
	LDC f2, c_2p5
	fctiw f1, f2
	CHECKD 50, 51, f1, 0xFFF80000, 0x00000002
	LDC f2, c_m0p3
	fctiwz f1, f2
	CHECKD 52, 53, f1, 0xFFF80001, 0x00000000
	LDC f2, c_mzero
	fctiw f1, f2
	CHECKD 54, 55, f1, 0xFFF80001, 0x00000000
	LDC f2, c_m1
	fctiw f1, f2
	CHECKD 56, 57, f1, 0xFFF80000, 0xFFFFFFFF
	FCLR
	mtfsfi 7, 1
	mffs f1
	CHECKD 58, 59, f1, 0xFFF80000, 0x00000001
	mtfsfi 7, 0

	//single multiplies : frC rounded to 25 bits , 1 * (1 + 2^-24 + 2^-26) -> 1 * (1 + 2^-24) -> tie -> 1.0
	FCLR
	LDC f2, c_one
	LDC f3, c_c26
	LDC f4, c_zero
	fmuls f1, f2, f3
	CHECKD 60, 61, f1, 0x3FF00000, 0x00000000
	fmadds f1, f2, f3, f4
	CHECKD 62, 63, f1, 0x3FF00000, 0x00000000
	//frA isn't rounded
	fmuls f1, f3, f2
	CHECKD 64, 65, f1, 0x3FF00000, 0x20000000
	fadds f1, f3, f4
	CHECKD 66, 67, f1, 0x3FF00000, 0x20000000
	//doubles aren't
	fmul f1, f2, f3
	CHECKD 68, 69, f1, 0x3FF00000, 0x14000000

	//single results in the f32 denormal range : fprf denormal , ux
	FCLR
	LDC f2, c_smin
	LDC f3, c_half
	fmuls f1, f2, f3
	CHECKD 70, 71, f1, 0x38000000, 0x00000000
	CHECKFS 72, 0x00014000
	FCLR
	LDC f2, c_sminp
	LDC f3, c_two
	fdivs f1, f2, f3
	CHECKD 73, 74, f1, 0x38000000, 0x00000000
	CHECKFS 75, 0x8A034000
	FCLR
	fneg f2, f2
	fdivs f1, f2, f3
	CHECKD 76, 77, f1, 0xB8000000, 0x00000000
	CHECKFS 78, 0x8A038000

	//fp unavailable : copy the handler to 0x800
	LI32 r9, fpu_h
	LI32 r11, 0x80000800
	li r12, 5
	mtctr r12
1:	lwz r0, 0(r9)
	stw r0, 0(r11)
	addi r9, r9, 4
	addi r11, r11, 4
	bdnz 1b
	LI32 r11, 0x80000800
	dcbst 0, r11
	sync
	icbi 0, r11
	isync
	LDC f2, c_one
	li r28, 0
	mfmsr r27
	li r0, 0x2000
	andc r26, r27, r0
	mtmsr r26
	isync
	fadd f1, f2, f2
	CHECK 80, r28, 1
	CHECKD 81, 82, f1, 0x40000000, 0x00000000
	mfmsr r10
	andi. r10, r10, 0x2000
	CHECK 83, r10, 0x2000
	//fpscr ops too
	mtmsr r26
	isync
	mffs f1
	CHECK 84, r28, 2
	mtmsr r27
	isync

	FCLR
	TEST_END

//0x800 handler : count , srr1 |= msr[fp] , back to the faulting op
fpu_h:
	addi r28, r28, 1
	mfspr r29, 27
	ori r29, r29, 0x2000
	mtspr 27, r29
	rfi
