//unaligned loads/stores , offsets 1/2/3 mod 4 , across words , a 32 byte line and a 4K page
//every result is checked against the be byte image (qemu's 750 agrees)
#include "test.h"

	.bss
	.balign 4096
b_page:
	.space 8192

	TEST_BEGIN

	//b_page[i]=i for i<64
	LI32 r20, b_page
	mr r21, r20
	li r9, 0
1:	stb r9, 0(r21)
	addi r21, r21, 1
	addi r9, r9, 1
	cmpwi r9, 64
	blt 1b

	//loads
	lwz r10, 1(r20)
	CHECK 1, r10, 0x01020304
	lwz r10, 2(r20)
	CHECK 2, r10, 0x02030405
	lwz r10, 3(r20)
	CHECK 3, r10, 0x03040506
	lhz r10, 1(r20)
	CHECK 4, r10, 0x0102
	lhz r10, 3(r20)
	CHECK 5, r10, 0x0304
	lwz r10, 30(r20)
	CHECK 6, r10, 0x1E1F2021
	lhz r10, 31(r20)
	CHECK 7, r10, 0x1F20
	lwz r10, 61(r20)
	CHECK 8, r10, 0x3D3E3F00

	//stw at +5 , read back bytewise and as the two words it straddles
	LI32 r12, 0xA1B2C3D4
	stw r12, 5(r20)
	lbz r10, 5(r20)
	CHECK 9, r10, 0xA1
	lbz r10, 8(r20)
	CHECK 10, r10, 0xD4
	lwz r10, 4(r20)
	CHECK 11, r10, 0x04A1B2C3
	lwz r10, 8(r20)
	CHECK 12, r10, 0xD4090A0B
	lwz r10, 5(r20)
	CHECK 13, r10, 0xA1B2C3D4

	//sth across a word
	LI32 r12, 0xE1F2
	sth r12, 11(r20)
	lwz r10, 8(r20)
	CHECK 14, r10, 0xD4090AE1
	lwz r10, 12(r20)
	CHECK 15, r10, 0xF20D0E0F
	lhz r10, 11(r20)
	CHECK 16, r10, 0xE1F2

	//stw across the 32 byte line
	LI32 r12, 0x11223344
	stw r12, 31(r20)
	lwz r10, 28(r20)
	CHECK 17, r10, 0x1C1D1E11
	lwz r10, 32(r20)
	CHECK 18, r10, 0x22334423
	lbz r10, 31(r20)
	CHECK 19, r10, 0x11
	lbz r10, 34(r20)
	CHECK 20, r10, 0x44

	//stw at +2 , stb at odd bytes , sth at +1
	LI32 r12, 0x55667788
	stw r12, 2(r20)
	lwz r10, 0(r20)
	CHECK 21, r10, 0x00015566
	lwz r10, 4(r20)
	CHECK 22, r10, 0x7788B2C3
	lhz r10, 3(r20)
	CHECK 23, r10, 0x6677
	li r12, 0x9A
	stb r12, 1(r20)
	li r12, 0x9B
	stb r12, 3(r20)
	lwz r10, 0(r20)
	CHECK 24, r10, 0x009A559B
	LI32 r12, 0xC0DE
	sth r12, 1(r20)
	lwz r10, 0(r20)
	CHECK 25, r10, 0x00C0DE9B

	//indexed forms
	li r13, 1
	lwzx r10, r20, r13
	CHECK 26, r10, 0xC0DE9B77
	li r13, 37
	LI32 r12, 0x0F1E2D3C
	stwx r12, r20, r13
	lwz r10, 36(r20)
	CHECK 27, r10, 0x240F1E2D
	lwz r10, 40(r20)
	CHECK 28, r10, 0x3C292A2B

	//4K page , bytes p-8..p+7 = 0x80..0x8F
	addi r22, r20, 4096
	addi r21, r22, -8
	li r9, 0x80
2:	stb r9, 0(r21)
	addi r21, r21, 1
	addi r9, r9, 1
	cmpwi r9, 0x90
	blt 2b

	lwz r10, -2(r22)
	CHECK 29, r10, 0x86878889
	lwz r10, -1(r22)
	CHECK 30, r10, 0x8788898A
	lwz r10, -3(r22)
	CHECK 31, r10, 0x85868788
	lhz r10, -1(r22)
	CHECK 32, r10, 0x8788
	LI32 r12, 0xCAFEBABE
	stw r12, -3(r22)
	lbz r10, -3(r22)
	CHECK 33, r10, 0xCA
	lbz r10, 0(r22)
	CHECK 34, r10, 0xBE
	lwz r10, -4(r22)
	CHECK 35, r10, 0x84CAFEBA
	lwz r10, 0(r22)
	CHECK 36, r10, 0xBE898A8B
	LI32 r12, 0x1357
	sth r12, -1(r22)
	lwz r10, -4(r22)
	CHECK 37, r10, 0x84CAFE13
	lbz r10, 0(r22)
	CHECK 38, r10, 0x57

	TEST_END
