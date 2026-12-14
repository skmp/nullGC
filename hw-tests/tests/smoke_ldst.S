//loads/stores, big endian byte order, data + bss sections
//known phase 2 cpu bugs are marked "bug:"
#include "test.h"

	.data
	.balign 32
d_words:
	.long 0x11223344, 0x8899AABB, 0xDEADBEEF, 0x00000000
d_half:
	.short 0x8001, 0x7FFE
d_bytes:
	.byte 0x80, 0x7F, 0x01, 0xFE

	.bss
	.balign 32
b_buf:
	.space 64

	TEST_BEGIN

	nop
	LI32 r20, d_words
	LI32 r21, b_buf

	//lwz / lhz / lbz from data, big endian
	lwz r10, 0(r20)
	CHECK 1, r10, 0x11223344
	lwz r10, 4(r20)
	CHECK 2, r10, 0x8899AABB
	lhz r10, 4(r20)
	CHECK 3, r10, 0x00008899
	lhz r10, 6(r20)
	CHECK 4, r10, 0x0000AABB
	lbz r10, 0(r20)
	CHECK 5, r10, 0x11
	lbz r10, 3(r20)
	CHECK 6, r10, 0x44
	lbz r10, 5(r20)
	CHECK 7, r10, 0x99
	LI32 r22, d_half
	lhz r10, 0(r22)
	CHECK 8, r10, 0x00008001
	lhz r10, 2(r22)
	CHECK 9, r10, 0x00007FFE
	LI32 r22, d_bytes
	lbz r10, 0(r22)
	CHECK 10, r10, 0x80
	lbz r10, 3(r22)
	CHECK 11, r10, 0xFE
	addi r22, r22, 4
	lwz r10, -16(r22)
	CHECK 12, r10, 0xDEADBEEF

	//bss starts zeroed
	lwz r10, 0(r21)
	CHECK 13, r10, 0
	lwz r10, 60(r21)
	CHECK 14, r10, 0

	//stw / stb / sth, read back at other widths
	LI32 r12, 0xA1B2C3D4
	stw r12, 0(r21)
	lwz r10, 0(r21)
	CHECK 15, r10, 0xA1B2C3D4
	lbz r10, 1(r21)
	CHECK 16, r10, 0xB2
	lhz r10, 2(r21)
	CHECK 17, r10, 0xC3D4
	li r12, 0x5A
	stb r12, 2(r21)
	lwz r10, 0(r21)
	CHECK 18, r10, 0xA1B25AD4
	LI32 r12, 0x12349876
	sth r12, 0(r21)
	lwz r10, 0(r21)
	CHECK 19, r10, 0x98765AD4
	stb r12, 7(r21)
	lwz r10, 4(r21)
	CHECK 20, r10, 0x00000076

	//indexed forms
	li r13, 8
	lwzx r10, r20, r13
	CHECK 21, r10, 0xDEADBEEF
	LI32 r12, 0x0BADF00D
	stwx r12, r21, r13
	lwz r10, 8(r21)
	CHECK 22, r10, 0x0BADF00D
	li r13, 1
	lbzx r10, r20, r13
	CHECK 23, r10, 0x22			//bug: lbzx uses d instead of rb

	//stwu updates ra
	addi r23, r21, 32
	li r12, 0x77
	stwu r12, -4(r23)
	addi r11, r21, 28
	CHECK_REG 24, r23, r11
	lwz r10, 28(r21)
	CHECK 25, r10, 0x77

	//ra=r0 in lwzx means 0, rb carries the full address
	li r0, 0x100
	lwzx r10, 0, r20
	CHECK 26, r10, 0x11223344

	TEST_END
