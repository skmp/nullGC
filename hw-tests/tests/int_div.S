//divw/divwu results the manual leaves undefined (x/0 , 0x80000000/-1)
//ngc-no-oracle	//qemu leaves rA in rD for these , the gekko does not
//expected values : the behaviour reported for gekko/broadway hardware , divw gives rA's sign spread
//(0 for rA >= 0 , 0xFFFFFFFF for rA < 0 , so 0x80000000/-1 -> 0xFFFFFFFF) , divwu gives 0 , ov=1 w/ oe
//(not measured here , no hw at hand , nullGC implements the same choice)
#include "test.h"

	.macro CHECK_XER id, val
	mfxer r3
	rlwinm r3, r3, 0, 0, 2
	T_CMP \id, \val
	.endm

	TEST_BEGIN

	CLR_XER
	li r12, 5
	li r13, 0
	divw r14, r12, r13
	CHECK 1, r14, 0
	li r12, -5
	divw r14, r12, r13
	CHECK 2, r14, 0xFFFFFFFF
	li r12, 0
	divw r14, r12, r13
	CHECK 3, r14, 0
	LI32 r12, 0x80000000
	divw r14, r12, r13
	CHECK 4, r14, 0xFFFFFFFF
	li r13, -1
	divw r14, r12, r13
	CHECK 5, r14, 0xFFFFFFFF
	CHECK_XER 6, 0			//no oe , xer untouched

	li r12, 5
	li r13, 0
	divwu r14, r12, r13
	CHECK 7, r14, 0
	li r12, -5
	divwu r14, r12, r13
	CHECK 8, r14, 0

	//oe + rc , cr0 from the value written , so after the ov update
	CLR_XER
	li r12, -5
	li r13, 0
	divwo. r14, r12, r13
	CHECK_CR 9, cr0, 9
	CHECK 10, r14, 0xFFFFFFFF
	CHECK_XER 11, 0xC0000000
	CLR_XER
	li r12, 7
	divwo. r14, r12, r13
	CHECK_CR 12, cr0, 3
	CHECK 13, r14, 0
	CLR_XER
	LI32 r12, 0x80000000
	li r13, -1
	divwo. r14, r12, r13
	CHECK_CR 14, cr0, 9
	CHECK 15, r14, 0xFFFFFFFF
	CLR_XER
	li r12, -1
	li r13, 0
	divwuo. r14, r12, r13
	CHECK_CR 16, cr0, 3
	CHECK 17, r14, 0
	CHECK_XER 18, 0xC0000000

	//rd = ra aliasing
	li r12, -9
	li r13, 0
	divw r12, r12, r13
	CHECK 19, r12, 0xFFFFFFFF

	TEST_END
