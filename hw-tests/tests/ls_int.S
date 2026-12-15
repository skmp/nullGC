//integer loads/stores : every update/indexed form , lha sign extension , byte reversed , lmw/stmw ,
//lswi/lswx/stswi/stswx (xer byte count) , lwarx/stwcx. , dcbz , cache/sync no-ops (+ lwsync)
//all expected values are the big endian byte image / pem semantics , qemu's 750 agrees (oracle)
//no invalid forms here (qemu traps them)
#include "test.h"

	.data
	.balign 32
d_src:
	.long 0x11223344, 0x8899AABB, 0xDEADBEEF, 0x01020304
	.long 0x7F80FF01, 0xCAFEBABE, 0x55667788, 0x99AABBCC
	.long 0x0A0B0C0D, 0x0E0F1011, 0x12131415, 0x16171819
	.long 0x1A1B1C1D, 0x1E1F2021, 0x22232425, 0x26272829

	.bss
	.balign 32
b_buf:
	.space 256

	TEST_BEGIN

	LI32 r20, d_src
	LI32 r21, b_buf

	//lha , sign extension both ways
	lha r10, 4(r20)
	CHECK 1, r10, 0xFFFF8899
	lha r10, 0(r20)
	CHECK 2, r10, 0x00001122
	lha r10, 18(r20)
	CHECK 3, r10, 0xFFFFFF01
	addi r22, r20, 16
	lha r10, -10(r22)
	CHECK 4, r10, 0xFFFFAABB

	//lhau / lhax / lhaux
	mr r22, r20
	lhau r10, 16(r22)
	CHECK 5, r10, 0x00007F80
	addi r11, r20, 16
	CHECK_REG 6, r22, r11
	li r13, 6
	lhax r10, r20, r13
	CHECK 7, r10, 0xFFFFAABB
	li r13, -8
	lhaux r10, r22, r13
	CHECK 8, r10, 0xFFFFDEAD
	addi r11, r20, 8
	CHECK_REG 9, r22, r11
	li r13, 4
	lhax r10, 0, r20
	CHECK 10, r10, 0x00001122

	//zero extending indexed + update
	li r13, 2
	lhzx r10, r20, r13
	CHECK 11, r10, 0x00003344
	mr r22, r20
	li r13, 4
	lhzux r10, r22, r13
	CHECK 12, r10, 0x00008899
	addi r11, r20, 4
	CHECK_REG 13, r22, r11
	lhzu r10, 2(r22)
	CHECK 14, r10, 0x0000AABB
	addi r11, r20, 6
	CHECK_REG 15, r22, r11
	li r13, 3
	lbzx r10, r20, r13
	CHECK 16, r10, 0x44
	lbzx r10, 0, r20
	CHECK 17, r10, 0x11
	mr r22, r20
	lbzu r10, 5(r22)
	CHECK 18, r10, 0x99
	addi r11, r20, 5
	CHECK_REG 19, r22, r11
	li r13, 10
	lbzux r10, r22, r13
	CHECK 20, r10, 0x04
	addi r11, r20, 15
	CHECK_REG 21, r22, r11
	mr r22, r20
	lwzu r10, 8(r22)
	CHECK 22, r10, 0xDEADBEEF
	li r13, -4
	lwzux r10, r22, r13
	CHECK 23, r10, 0x8899AABB
	addi r11, r20, 4
	CHECK_REG 24, r22, r11
	li r13, 20
	lwzx r10, r20, r13
	CHECK 25, r10, 0xCAFEBABE
	lwzx r10, 0, r20
	CHECK 26, r10, 0x11223344

	//stores , indexed + update
	li r12, 0x5A
	li r13, 1
	stbx r12, r21, r13
	li r12, 0x1234
	li r13, 2
	sthx r12, r21, r13
	lwz r10, 0(r21)
	CHECK 27, r10, 0x005A1234
	li r12, 0x77
	stbx r12, 0, r21
	lwz r10, 0(r21)
	CHECK 28, r10, 0x775A1234

	mr r23, r21
	li r12, 0x66
	stbu r12, 8(r23)
	addi r11, r21, 8
	CHECK_REG 29, r23, r11
	li r12, 0x7777
	sthu r12, 2(r23)
	addi r11, r21, 10
	CHECK_REG 30, r23, r11
	lwz r10, 8(r21)
	CHECK 31, r10, 0x66007777
	LI32 r12, 0xFEEDFACE
	li r13, 6
	stwux r12, r23, r13
	addi r11, r21, 16
	CHECK_REG 32, r23, r11
	lwz r10, 16(r21)
	CHECK 33, r10, 0xFEEDFACE
	LI32 r12, 0xA5A5C3C3
	stwu r12, 4(r23)
	addi r11, r21, 20
	CHECK_REG 34, r23, r11
	li r13, -3
	li r12, 0x3C
	stbux r12, r23, r13
	addi r11, r21, 17
	CHECK_REG 35, r23, r11
	li r13, 7
	LI32 r12, 0xBEEF
	sthux r12, r23, r13
	addi r11, r21, 24
	CHECK_REG 36, r23, r11
	lwz r10, 16(r21)
	CHECK 37, r10, 0xFE3CFACE
	lwz r10, 24(r21)
	CHECK 38, r10, 0xBEEF0000
	LI32 r12, 0x0BADCAFE
	li r13, 28
	stwx r12, r21, r13
	lwz r10, 28(r21)
	CHECK 39, r10, 0x0BADCAFE

	//byte reversed
	li r13, 0
	lwbrx r10, r20, r13
	CHECK 40, r10, 0x44332211
	li r13, 4
	lhbrx r10, r20, r13
	CHECK 41, r10, 0x00009988
	li r13, 1
	lwbrx r10, r20, r13
	CHECK 42, r10, 0x88443322
	LI32 r12, 0xA1B2C3D4
	li r13, 32
	stwbrx r12, r21, r13
	lwz r10, 32(r21)
	CHECK 43, r10, 0xD4C3B2A1
	li r0, 0
	stw r0, 36(r21)
	li r13, 37
	sthbrx r12, r21, r13
	lwz r10, 36(r21)
	CHECK 44, r10, 0x00D4C300

	//lmw / stmw
	lmw r26, 16(r20)
	CHECK 45, r26, 0x7F80FF01
	CHECK 46, r27, 0xCAFEBABE
	CHECK 47, r31, 0x0E0F1011
	addi r22, r21, 64
	stmw r27, 4(r22)
	lwz r10, 68(r21)
	CHECK 48, r10, 0xCAFEBABE
	lwz r10, 84(r21)
	CHECK 49, r10, 0x0E0F1011
	lwz r10, 64(r21)
	CHECK 50, r10, 0

	//lswi , 7 bytes -> r10 full , r11 3 bytes + 0 pad
	addi r22, r20, 1
	lswi r10, r22, 7
	CHECK 51, r10, 0x22334488
	CHECK 52, r11, 0x99AABB00
	//nb=0 is 32 bytes
	lswi r24, r20, 0
	CHECK 53, r24, 0x11223344
	CHECK 54, r30, 0x55667788
	CHECK 55, r31, 0x99AABBCC
	//wraps r31 -> r0
	lswi r31, r20, 6
	CHECK 56, r31, 0x11223344
	CHECK 57, r0, 0x88990000

	//lswx , n = xer[bc]
	li r12, 5
	mtxer r12
	li r13, 8
	lswx r10, r20, r13
	CHECK 58, r10, 0xDEADBEEF
	CHECK 59, r11, 0x01000000
	//bc=0 , rd unchanged
	CLR_XER
	LI32 r10, 0x5555AAAA
	lswx r10, r20, r13
	CHECK 60, r10, 0x5555AAAA

	//stswi / stswx
	LI32 r10, 0x41424344
	LI32 r11, 0x45464748
	addi r22, r21, 96
	li r0, -1
	stw r0, 96(r21)
	stw r0, 100(r21)
	stswi r10, r22, 6
	lwz r12, 96(r21)
	CHECK 61, r12, 0x41424344
	lwz r12, 100(r21)
	CHECK 62, r12, 0x4546FFFF
	li r12, 3
	mtxer r12
	li r13, 105
	stw r0, 104(r21)
	stswx r11, r21, r13
	lwz r12, 104(r21)
	CHECK 63, r12, 0xFF454647
	CLR_XER

	//lwarx / stwcx.
	LI32 r12, 0x13579BDF
	stw r12, 128(r21)
	addi r22, r21, 128
	lwarx r10, 0, r22
	CHECK 64, r10, 0x13579BDF
	LI32 r12, 0x2468ACE0
	stwcx. r12, 0, r22
	CHECK_CR 65, cr0, 2
	lwz r10, 128(r21)
	CHECK 66, r10, 0x2468ACE0
	//no reservation now , fails , memory unchanged
	LI32 r12, 0x0F0F0F0F
	stwcx. r12, 0, r22
	CHECK_CR 67, cr0, 0
	lwz r10, 128(r21)
	CHECK 68, r10, 0x2468ACE0
	//cr0[so] = xer[so]
	LI32 r12, 0x80000000
	mtxer r12
	li r13, 128
	lwarx r10, r21, r13
	stwcx. r10, r21, r13
	CHECK_CR 69, cr0, 3
	stwcx. r10, r21, r13
	CHECK_CR 70, cr0, 1
	CLR_XER

	//dcbz , the 32 byte line holding ea , aligned down
	addi r22, r21, 160
	li r12, -1
	li r13, 0
1:	stwx r12, r22, r13
	addi r13, r13, 4
	cmpwi r13, 96
	blt 1b
	addi r22, r21, 192
	li r13, 13
	dcbz r22, r13
	lwz r10, 188(r21)
	CHECK 71, r10, 0xFFFFFFFF
	lwz r10, 192(r21)
	CHECK 72, r10, 0
	lwz r10, 220(r21)
	CHECK 73, r10, 0
	lwz r10, 224(r21)
	CHECK 74, r10, 0xFFFFFFFF
	//ra=0 form
	addi r22, r21, 224
	dcbz 0, r22
	lwz r10, 224(r21)
	CHECK 75, r10, 0
	lwz r10, 252(r21)
	CHECK 76, r10, 0

	//cache / sync ops , no visible effect
	addi r22, r21, 32
	dcbst 0, r22
	dcbf 0, r22
	dcbt 0, r22
	dcbtst 0, r22
	icbi 0, r22
	eieio
	sync
	isync
	lwz r10, 32(r21)
	CHECK 77, r10, 0xD4C3B2A1
	//sync w/ l=1 (later isas' lwsync , sdl2's spinlock unlock) : l is ignored , no program exception
	li r10, 1
	.long 0x7C2004AC
	addi r10, r10, 1
	CHECK 78, r10, 2

	TEST_END
