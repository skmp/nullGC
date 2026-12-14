//fp loads/stores : lfs/lfd/stfs/stfd , update + indexed forms , stfiwx
//lfs* convert exactly (snan kept , denormals normalized) , lfd/stfd move the raw 64 bits (snan kept)
//stfs values here are exact in single so rounding vs the pem slicing can't differ (gekko slicing : ls_sys)
//results are read back w/ stfd + lwz , qemu's 750 agrees (oracle)
#include "test.h"

	.data
	.balign 32
d_f32:
	.long 0x3FC00000	//0 1.5
	.long 0x00000001	//4 2^-149 , smallest denormal
	.long 0x7F800001	//8 snan
	.long 0xC0490FDB	//12 -pi
	.long 0x807FFFFF	//16 -largest denormal
	.long 0x7F800000	//20 +inf
	.long 0, 0
d_f64:
	.long 0x7FF00000, 0x00000001	//0 snan
	.long 0x12345678, 0x9ABCDEF0	//8
	.long 0x36A00000, 0x00000000	//16 2^-149
	.long 0xC0080000, 0x00000000	//24 -3.0
	.long 0x380FFFFF, 0xC0000000	//32 largest single denormal as double
	.long 0x47EFFFFF, 0xE0000000	//40 largest single
	.long 0, 0, 0, 0

	.bss
	.balign 32
b_buf:
	.space 128

	//f -> r10:r11 via b_buf+120
	.macro FBITS f
	stfd \f, 120(r21)
	lwz r10, 120(r21)
	lwz r11, 124(r21)
	.endm

	TEST_BEGIN

	LI32 r20, d_f32
	LI32 r21, b_buf
	LI32 r22, d_f64

	//lfs , exact single -> double
	lfs f1, 0(r20)
	FBITS f1
	CHECK 1, r10, 0x3FF80000
	CHECK 2, r11, 0
	//denormal , normalized
	lfs f2, 4(r20)
	FBITS f2
	CHECK 3, r10, 0x36A00000
	CHECK 4, r11, 0
	//snan stays signalling
	lfs f3, 8(r20)
	FBITS f3
	CHECK 5, r10, 0x7FF00000
	CHECK 6, r11, 0x20000000

	//lfsu / lfsx / lfsux
	mr r23, r20
	lfsu f4, 12(r23)
	addi r12, r20, 12
	CHECK_REG 7, r23, r12
	FBITS f4
	CHECK 8, r10, 0xC00921FB
	CHECK 9, r11, 0x60000000
	li r13, 16
	lfsx f5, r20, r13
	FBITS f5
	CHECK 10, r10, 0xB80FFFFF
	CHECK 11, r11, 0xC0000000
	li r13, 8
	lfsux f6, r23, r13
	addi r12, r20, 20
	CHECK_REG 12, r23, r12
	FBITS f6
	CHECK 13, r10, 0x7FF00000
	CHECK 14, r11, 0

	//lfd / stfd , raw bits
	lfd f7, 0(r22)
	FBITS f7
	CHECK 15, r10, 0x7FF00000
	CHECK 16, r11, 0x00000001
	mr r23, r22
	lfdu f8, 8(r23)
	addi r12, r22, 8
	CHECK_REG 17, r23, r12
	FBITS f8
	CHECK 18, r10, 0x12345678
	CHECK 19, r11, 0x9ABCDEF0
	li r13, 16
	lfdux f9, r23, r13
	addi r12, r22, 24
	CHECK_REG 20, r23, r12
	FBITS f9
	CHECK 21, r10, 0xC0080000
	CHECK 22, r11, 0
	li r13, 16
	lfdx f10, r22, r13
	FBITS f10
	CHECK 23, r10, 0x36A00000

	stfd f7, 0(r21)
	lwz r10, 0(r21)
	lwz r11, 4(r21)
	CHECK 24, r10, 0x7FF00000
	CHECK 25, r11, 0x00000001
	mr r23, r21
	stfdu f8, 8(r23)
	addi r12, r21, 8
	CHECK_REG 26, r23, r12
	lwz r10, 8(r21)
	lwz r11, 12(r21)
	CHECK 27, r10, 0x12345678
	CHECK 28, r11, 0x9ABCDEF0
	li r13, 8
	stfdx f9, r23, r13
	lwz r10, 16(r21)
	CHECK 29, r10, 0xC0080000
	stfdux f10, r23, r13
	addi r12, r21, 16
	CHECK_REG 30, r23, r12
	lwz r10, 16(r21)
	lwz r11, 20(r21)
	CHECK 31, r10, 0x36A00000
	CHECK 32, r11, 0

	//stfs , double -> single
	stfs f1, 32(r21)
	lwz r10, 32(r21)
	CHECK 33, r10, 0x3FC00000
	//denormal single range , denormalized
	stfs f10, 36(r21)
	lwz r10, 36(r21)
	CHECK 34, r10, 0x00000001
	lfd f11, 32(r22)
	mr r23, r21
	stfsu f11, 40(r23)
	addi r12, r21, 40
	CHECK_REG 35, r23, r12
	lwz r10, 40(r21)
	CHECK 36, r10, 0x007FFFFF
	li r13, 4
	stfsx f9, r23, r13
	lwz r10, 44(r21)
	CHECK 37, r10, 0xC0400000
	lfd f12, 40(r22)
	li r13, 8
	stfsux f12, r23, r13
	addi r12, r21, 48
	CHECK_REG 38, r23, r12
	lwz r10, 48(r21)
	CHECK 39, r10, 0x7F7FFFFF
	//snan , inf keep their bits
	stfs f3, 52(r21)
	lwz r10, 52(r21)
	CHECK 40, r10, 0x7F800001
	lfs f13, 20(r20)
	stfs f13, 56(r21)
	lwz r10, 56(r21)
	CHECK 41, r10, 0x7F800000
	//lfs -> stfs round trips every single
	lfs f14, 16(r20)
	stfs f14, 60(r21)
	lwz r10, 60(r21)
	CHECK 42, r10, 0x807FFFFF

	//stfiwx , low word of the raw bits
	li r13, 64
	stfiwx f8, r21, r13
	lwz r10, 64(r21)
	CHECK 43, r10, 0x9ABCDEF0
	stfiwx f7, r21, r13
	lwz r10, 64(r21)
	CHECK 44, r10, 0x00000001

	TEST_END
