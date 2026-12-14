//load/store forms the interpreter does not have yet (phase 2), nullGC stops at the first missing one
//nimp: lha lhax lhzx stbx sthx lwzu lbzu lhzu lhau stbu sthu lwzux stwux lmw stmw lwbrx stwbrx lhbrx sthbrx
#include "test.h"

	.data
	.balign 32
d_words:
	.long 0x11223344, 0x8899AABB, 0xDEADBEEF, 0x01020304

	.bss
	.balign 32
b_buf:
	.space 64

	TEST_BEGIN

	LI32 r20, d_words
	LI32 r21, b_buf

	//sign extending half loads
	lha r10, 4(r20)
	CHECK 1, r10, 0xFFFF8899
	lha r10, 0(r20)
	CHECK 2, r10, 0x00001122
	li r13, 6
	lhax r10, r20, r13
	CHECK 3, r10, 0xFFFFAABB
	lhzx r10, r20, r13
	CHECK 4, r10, 0x0000AABB

	//indexed byte/half stores
	li r12, 0x5A
	li r13, 1
	stbx r12, r21, r13
	li r12, 0x1234
	li r13, 2
	sthx r12, r21, r13
	lwz r10, 0(r21)
	CHECK 5, r10, 0x005A1234

	//update forms leave ea in ra
	mr r22, r20
	lwzu r10, 4(r22)
	CHECK 6, r10, 0x8899AABB
	addi r11, r20, 4
	CHECK_REG 7, r22, r11
	lbzu r10, 1(r22)
	CHECK 8, r10, 0x99
	lhzu r10, 1(r22)
	CHECK 9, r10, 0xAABB
	lhau r10, -4(r22)
	CHECK 10, r10, 0x00003344
	addi r11, r20, 2
	CHECK_REG 11, r22, r11
	li r13, 10
	lwzux r10, r22, r13
	CHECK 12, r10, 0x01020304
	addi r11, r20, 12
	CHECK_REG 13, r22, r11

	mr r23, r21
	li r12, 0x66
	stbu r12, 8(r23)
	li r12, 0x7777
	sthu r12, 2(r23)
	lwz r10, 8(r21)
	CHECK 14, r10, 0x66007777
	addi r11, r21, 10
	CHECK_REG 15, r23, r11
	LI32 r12, 0xFEEDFACE
	li r13, 6
	stwux r12, r23, r13
	lwz r10, 16(r21)
	CHECK 16, r10, 0xFEEDFACE
	addi r11, r21, 16
	CHECK_REG 17, r23, r11

	//lmw / stmw
	lmw r28, 0(r20)
	CHECK 18, r28, 0x11223344
	CHECK 19, r31, 0x01020304
	stmw r28, 32(r21)
	lwz r10, 36(r21)
	CHECK 20, r10, 0x8899AABB
	lwz r10, 44(r21)
	CHECK 21, r10, 0x01020304

	//byte reversed
	li r13, 0
	lwbrx r10, r20, r13
	CHECK 22, r10, 0x44332211
	lhbrx r10, r20, r13
	CHECK 23, r10, 0x00002211
	LI32 r12, 0xA1B2C3D4
	stwbrx r12, r21, r13
	lwz r10, 0(r21)
	CHECK 24, r10, 0xD4C3B2A1
	li r0, 0
	stw r0, 0(r21)
	sthbrx r12, r21, r13
	lwz r10, 0(r21)
	CHECK 25, r10, 0xD4C30000

	TEST_END
