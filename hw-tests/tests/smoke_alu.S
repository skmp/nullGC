//integer arith/logical/compare, only ops the interpreter has today
//known phase 2 cpu bugs are marked "bug:", those checks fail on nullGC for now
#include "test.h"

	TEST_BEGIN

	//addi / li, ra=0 reads as literal 0
	li r10, 0x1234
	CHECK 1, r10, 0x00001234
	li r10, -1
	CHECK 2, r10, 0xFFFFFFFF
	addi r10, r10, 2
	CHECK 3, r10, 1
	li r11, 0x7FFF
	addi r11, r11, 0x7FFF
	CHECK 4, r11, 0x0000FFFE
	li r0, 100
	addi r10, 0, 5			//ra field 0, not r0
	CHECK 5, r10, 5

	//addis / lis
	lis r10, 0x1234
	CHECK 6, r10, 0x12340000
	lis r10, -1
	CHECK 7, r10, 0xFFFF0000
	lis r10, -0x8000
	CHECK 8, r10, 0x80000000
	addis r11, r10, 1
	CHECK 9, r11, 0x80010000
	addis r11, r10, -1
	CHECK 10, r11, 0x7FFF0000

	//ori / oris / xoris zero extend
	li r10, 0
	ori r10, r10, 0xFFFF
	CHECK 11, r10, 0x0000FFFF
	oris r10, r10, 0xABCD
	CHECK 12, r10, 0xABCDFFFF
	xoris r10, r10, 0xFFFF
	CHECK 13, r10, 0x5432FFFF

	//add / subf (subf rd,ra,rb = rb-ra)
	LI32 r12, 0x7FFFFFFF
	li r13, 1
	add r14, r12, r13
	CHECK 14, r14, 0x80000000
	subf r14, r13, r12
	CHECK 15, r14, 0x7FFFFFFE
	subf r14, r12, r13
	CHECK 16, r14, 0x80000002
	LI32 r12, 0x89ABCDEF
	LI32 r13, 0x76543211
	add r14, r12, r13
	CHECK 17, r14, 0x00000000

	//or / xor
	LI32 r12, 0xF0F0F0F0
	LI32 r13, 0x00FF00FF
	or r14, r12, r13
	CHECK 18, r14, 0xF0FFF0FF
	xor r14, r12, r13
	CHECK 19, r14, 0xF00FF00F
	xor r14, r12, r12
	CHECK 20, r14, 0

	//Rc=1 sets cr0 from the signed result (so stays 0, xer cleared)
	CLR_XER
	add. r14, r12, r13
	CHECK_CR 21, cr0, 8
	xor. r14, r12, r12
	CHECK_CR 22, cr0, 2
	or. r14, r13, r13
	CHECK_CR 23, cr0, 4

	//cmp signed, cmpli unsigned, cmpi with cr fields other than 0
	li r12, -1
	li r13, 1
	cmpw cr1, r12, r13
	CHECK_CR 24, cr1, 8
	cmpw cr2, r13, r12
	CHECK_CR 25, cr2, 4
	cmpw cr3, r13, r13
	CHECK_CR 26, cr3, 2
	cmplwi cr4, r12, 1
	CHECK_CR 27, cr4, 4
	cmplwi cr5, r13, 0xFFFF
	CHECK_CR 28, cr5, 8
	cmpwi cr6, r12, -1
	CHECK_CR 29, cr6, 2
	cmpwi cr7, r12, 0
	CHECK_CR 30, cr7, 8
	LI32 r12, 0x80000000
	cmpwi cr1, r12, 0x7FFF
	CHECK_CR 31, cr1, 8
	cmplwi cr1, r12, 0x7FFF
	CHECK_CR 32, cr1, 4

	//extsb / extsh
	li r12, 0x80
	extsb r14, r12
	CHECK 33, r14, 0xFFFFFF80
	li r12, 0x7F
	extsb r14, r12
	CHECK 34, r14, 0x0000007F
	LI32 r12, 0x12348000
	extsh r14, r12
	CHECK 35, r14, 0xFFFF8000
	extsb. r14, r12
	CHECK_CR 36, cr0, 2

	//rlwinm and its mnemonics
	LI32 r12, 0x12345678
	slwi r14, r12, 4
	CHECK 37, r14, 0x23456780
	srwi r14, r12, 4
	CHECK 38, r14, 0x01234567
	rotlwi r14, r12, 8
	CHECK 39, r14, 0x34567812
	clrlwi r14, r12, 16
	CHECK 40, r14, 0x00005678
	extrwi r14, r12, 8, 8
	CHECK 41, r14, 0x00000034
	rlwinm r14, r12, 0, 28, 3
	CHECK 42, r14, 0x10000008
	rlwinm r14, r12, 0, 0, 31
	CHECK 43, r14, 0x12345678
	rlwinm. r14, r12, 0, 31, 31
	CHECK_CR 44, cr0, 2

	//srawi, ca set only when a negative value loses one bits
	CLR_XER
	li r12, -5
	srawi r14, r12, 1
	CHECK 45, r14, 0xFFFFFFFD
	CHECK_CA 46, 1
	li r12, -4
	srawi r14, r12, 1
	CHECK 47, r14, 0xFFFFFFFE
	CHECK_CA 48, 0
	li r12, 5
	srawi r14, r12, 1
	CHECK 49, r14, 2
	CHECK_CA 50, 0
	LI32 r12, 0x80000000
	srawi r14, r12, 31
	CHECK 51, r14, 0xFFFFFFFF
	CHECK_CA 52, 0

	//mullw / mulli / mulhw
	LI32 r12, 0x12345678
	li r13, 16
	mullw r14, r12, r13
	CHECK 53, r14, 0x23456780
	li r12, -3
	li r13, 7
	mullw r14, r12, r13
	CHECK 54, r14, 0xFFFFFFEB
	mulli r14, r12, -100
	CHECK 55, r14, 300
	LI32 r12, 0x10000
	mullw r14, r12, r12
	CHECK 56, r14, 0
	LI32 r12, 0x80000000
	li r13, 2
	mulhw r14, r12, r13
	CHECK 57, r14, 0xFFFFFFFF		//bug: mulhw zero extends
	LI32 r12, 0x10000
	mulhw r14, r12, r12
	CHECK 58, r14, 1

	//divw truncates toward zero
	li r12, 100
	li r13, 7
	divw r14, r12, r13
	CHECK 59, r14, 14
	li r12, -100
	divw r14, r12, r13
	CHECK 60, r14, 0xFFFFFFF2
	li r13, -7
	divw r14, r12, r13
	CHECK 61, r14, 14

	//addic / addic. / subfic / subfe / addze carry chain
	CLR_XER
	li r12, -1
	li r14, 0x55
	addic r14, r12, 1
	CHECK 62, r14, 0			//bug: addic writes ra
	CHECK_CA 63, 1
	li r12, 10
	addic r14, r12, 1
	CHECK 64, r14, 11			//bug: addic writes ra
	CHECK_CA 65, 0
	li r12, 1
	addic. r14, r12, -1
	CHECK 66, r14, 0
	CHECK_CA 67, 1
	addic. r14, r12, -1
	CHECK_CR 68, cr0, 2
	li r12, 3
	subfic r14, r12, 5
	CHECK 69, r14, 2
	CHECK_CA 70, 1
	li r12, 6
	subfic r14, r12, 5
	CHECK 71, r14, 0xFFFFFFFF
	CHECK_CA 72, 0
	li r12, 0
	subfic r14, r12, -1
	CHECK 73, r14, 0xFFFFFFFF
	CHECK_CA 74, 1			//bug: subfic simm -1 loses ca
	//64 bit add 0x00000001_FFFFFFFF + 0x00000000_00000001 via addic/addze
	CLR_XER
	li r12, -1
	addic r16, r12, 1		//lo, ca=1 (dest is not ra, see bug above)
	li r13, 1
	addze r17, r13
	CHECK 75, r17, 2
	CHECK_CA 76, 0
	//64 bit sub 0x00000002_00000000 - 0x00000000_00000001 via subfic/subfe
	li r12, 1
	subfic r16, r12, 0		//lo = 0-1, ca=0 (borrow)
	CHECK 77, r16, 0xFFFFFFFF
	CHECK_CA 78, 0
	li r12, 0
	li r13, 2
	subfe r17, r12, r13		//hi = 2 + ~0 + ca = 1
	CHECK 79, r17, 1
	CHECK_CA 80, 1

	TEST_END
