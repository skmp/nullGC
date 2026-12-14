//integer ops the interpreter does not have yet (phase 2), nullGC stops at the first missing one
//nimp: and andc andi. andis. xori nor nand eqv orc cntlzw slw srw sraw rlwimi rlwnm neg cmpl
//      addc adde addme subfc subfze mulhwu divwu mfcr mtcrf mcrxr bcctr
#include "test.h"

	TEST_BEGIN

	//logical
	CLR_XER
	LI32 r12, 0xF0F0F0F0
	LI32 r13, 0x00FF00FF
	and r14, r12, r13
	CHECK 1, r14, 0x00F000F0
	andc r14, r12, r13
	CHECK 2, r14, 0xF000F000
	nor r14, r12, r13
	CHECK 3, r14, 0x0F000F00
	nand r14, r12, r13
	CHECK 4, r14, 0xFF0FFF0F
	eqv r14, r12, r13
	CHECK 5, r14, 0x0FF00FF0
	orc r14, r12, r13
	CHECK 6, r14, 0xFFF0FFF0
	andi. r14, r12, 0x0FF0
	CHECK 7, r14, 0x000000F0
	andi. r14, r12, 0x0F0F
	CHECK_CR 8, cr0, 2
	andis. r14, r12, 0xFF00
	CHECK_CR 9, cr0, 8
	CHECK 10, r14, 0xF0000000
	xori r14, r12, 0xFFFF
	CHECK 11, r14, 0xF0F00F0F

	//cntlzw
	li r12, 0
	cntlzw r14, r12
	CHECK 12, r14, 32
	li r12, 1
	cntlzw r14, r12
	CHECK 13, r14, 31
	LI32 r12, 0x00800000
	cntlzw r14, r12
	CHECK 14, r14, 8

	//shifts use 6 bits of rb, 32..63 give 0 (or all sign bits for sraw)
	LI32 r12, 0x80000001
	li r13, 4
	slw r14, r12, r13
	CHECK 15, r14, 0x00000010
	srw r14, r12, r13
	CHECK 16, r14, 0x08000000
	li r13, 32
	slw r14, r12, r13
	CHECK 17, r14, 0
	srw r14, r12, r13
	CHECK 18, r14, 0
	CLR_XER
	li r13, 4
	sraw r14, r12, r13
	CHECK 19, r14, 0xF8000000
	CHECK_CA 20, 1
	li r13, 40
	sraw r14, r12, r13
	CHECK 21, r14, 0xFFFFFFFF
	CHECK_CA 22, 1

	//rlwimi / rlwnm
	LI32 r14, 0xFFFFFFFF
	LI32 r12, 0x12345678
	rlwimi r14, r12, 8, 8, 15
	CHECK 23, r14, 0xFF56FFFF
	li r13, 36
	rlwnm r14, r12, r13, 0, 31
	CHECK 24, r14, 0x23456781

	//neg
	li r12, 5
	neg r14, r12
	CHECK 25, r14, 0xFFFFFFFB
	LI32 r12, 0x80000000
	neg r14, r12
	CHECK 26, r14, 0x80000000

	//cmpl
	li r12, -1
	li r13, 1
	cmplw cr1, r12, r13
	CHECK_CR 27, cr1, 4

	//carrying add/sub
	CLR_XER
	li r12, -1
	li r13, 1
	addc r14, r12, r13
	CHECK 28, r14, 0
	CHECK_CA 29, 1
	adde r14, r13, r13
	CHECK 30, r14, 3
	CHECK_CA 31, 0
	subfc r14, r13, r12
	CHECK 32, r14, 0xFFFFFFFE
	CHECK_CA 33, 1
	li r12, 0
	addme r14, r12
	CHECK 34, r14, 0
	CHECK_CA 35, 1
	subfze r14, r12
	CHECK 36, r14, 0
	CHECK_CA 37, 1

	//unsigned mul high / div
	LI32 r12, 0x80000000
	li r13, 2
	mulhwu r14, r12, r13
	CHECK 38, r14, 1
	li r12, -1
	li r13, 16
	divwu r14, r12, r13
	CHECK 39, r14, 0x0FFFFFFF

	//mfcr / mtcrf
	LI32 r12, 0x12345678
	mtcrf 0xFF, r12
	mfcr r14
	CHECK 40, r14, 0x12345678
	mtcrf 0xFF, r12
	li r13, 0
	mtcrf 0x01, r13
	mfcr r14
	CHECK 41, r14, 0x12345670

	//mcrxr moves so/ov/ca into a cr field and clears them
	LI32 r12, 0xE0000000
	mtxer r12
	mcrxr cr2
	CHECK_CR 42, cr2, 14
	mfxer r14
	CHECK 43, r14, 0

	//bcctr / bctrl
	LI32 r12, 1f
	mtctr r12
	li r10, 0
	bctr
	li r10, 1
1:	CHECK 44, r10, 0
	LI32 r12, sub_set
	mtctr r12
	li r10, 0
	bctrl
	CHECK 45, r10, 0x55

	TEST_END

sub_set:
	li r10, 0x55
	blr
