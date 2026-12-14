//psq_l/psq_st quantization (gqr types, scales, w bit) and the update/indexed forms
//ngc-no-oracle
//qemu's 750 has no psq_*, the expected values follow the gekko manual's gqr definition:
//  gqr = ld_scale(6, signed) << 24 | ld_type << 16 | st_scale << 8 | st_type
//  types 0 f32, 4 u8, 5 u16, 6 s8, 7 s16 ; f32 ignores the scale
//  load: int * 2^-ld_scale ; store: value * 2^st_scale, saturated to the type range
//  w=1 moves ps0 only, a load sets ps1 = 1.0 ; a pair is ps0 at ea, ps1 right after it
//only integral store values are used (no float -> int rounding question)
#include "test.h"
	.machine "750cl"

	//both lanes as f32 (gqr0)
	.macro CHECK_PS id, fr, v0, v1
	psq_st \fr, 0(r31), 0, 0
	lwz r30, 0(r31)
	CHECK \id, r30, \v0
	lwz r30, 4(r31)
	CHECK \id+1, r30, \v1
	.endm

	//refill the store buffer with 0xAA
	.macro FILL_Q
	LI32 r3, 0xAAAAAAAA
	stw r3, 0(r21)
	stw r3, 4(r21)
	stw r3, 8(r21)
	stw r3, 12(r21)
	.endm

	.macro SETGQR n, v
	LI32 r3, \v
	mtspr 912+\n, r3
	.endm

	.data
	.balign 32
d_u8:
	.byte 0x01, 0xFF, 0x80, 0x7F, 0x03, 0x05, 0x00, 0x00
d_u16:
	.short 0x1234, 0xFFFF, 0x8000, 0x7FFF, 0x0100, 0xFF00, 0x0000, 0x0000
d_f32:
	.long 0x40400000, 0x00000000	//(3.0, 0)
	.long 0x3F000000, 0x3F400000	//(0.5, 0.75)
	.long 0x3F800000, 0x43960000	//(1.0, 300.0)
	.long 0xC0A00000, 0x40000000	//(-5.0, 2.0)
	.long 0xC3480000, 0x43480000	//(-200.0, 200.0)
	.long 0x3F800000, 0x40200000	//(1.0, 2.5)
	.long 0x42C80000, 0xC2C80000	//(100.0, -100.0)
	.long 0x471C4000, 0xC71C4000	//(40000.0, -40000.0)

	.bss
	.balign 32
b_buf:
	.space 32
b_q:
	.space 32

	TEST_BEGIN

	//hid2 pse+lsqe, msr fp
	mfspr r3, 920
	oris r3, r3, 0xA000
	mtspr 920, r3
	mfmsr r3
	ori r3, r3, 0x2000
	mtmsr r3
	isync
	SETGQR 0, 0x00000000
	SETGQR 1, 0x00040004	//u8
	SETGQR 2, 0x00060006	//s8
	SETGQR 3, 0x00050005	//u16
	SETGQR 4, 0x00070007	//s16
	SETGQR 5, 0x08070405	//ld s16 scale 8 , st u16 scale 4
	SETGQR 6, 0x3E043F07	//ld u8 scale -2 , st s16 scale -1
	SETGQR 7, 0x05000500	//f32 , scale 5 ignored
	LI32 r31, b_buf
	LI32 r21, b_q
	LI32 r22, d_u8
	LI32 r23, d_u16
	LI32 r24, d_f32

	//dequantize
	psq_l f1, 0(r22), 0, 1
	CHECK_PS 1, f1, 0x3F800000, 0x437F0000		//u8 (1, 255)
	psq_l f1, 2(r22), 0, 2
	CHECK_PS 3, f1, 0xC3000000, 0x42FE0000		//s8 (-128, 127)
	psq_l f1, 2(r22), 0, 1
	CHECK_PS 5, f1, 0x43000000, 0x42FE0000		//u8 (128, 127)
	psq_l f1, 0(r23), 0, 3
	CHECK_PS 7, f1, 0x4591A000, 0x477FFF00		//u16 (4660, 65535)
	psq_l f1, 4(r23), 0, 4
	CHECK_PS 9, f1, 0xC7000000, 0x46FFFE00		//s16 (-32768, 32767)
	psq_l f1, 8(r23), 0, 5
	CHECK_PS 11, f1, 0x3F800000, 0xBF800000		//s16 * 2^-8 (1, -1)
	psq_l f1, 4(r22), 0, 6
	CHECK_PS 13, f1, 0x41400000, 0x41A00000		//u8 * 2^2 (12, 20)
	//w=1 : one element , ps1 = 1.0
	psq_l f1, 1(r22), 1, 1
	CHECK_PS 15, f1, 0x437F0000, 0x3F800000		//(255, 1)
	psq_l f1, 2(r23), 1, 4
	CHECK_PS 17, f1, 0xBF800000, 0x3F800000		//s16 0xFFFF (-1, 1)
	psq_l f1, 0(r24), 1, 7
	CHECK_PS 19, f1, 0x40400000, 0x3F800000		//f32 (3, 1)
	psq_l f1, 8(r24), 0, 7
	CHECK_PS 21, f1, 0x3F000000, 0x3F400000		//f32 , no scale

	//quantize
	psq_l f2, 16(r24), 0, 0		//(1, 300)
	psq_l f3, 24(r24), 0, 0		//(-5, 2)
	psq_l f4, 32(r24), 0, 0		//(-200, 200)
	psq_l f5, 40(r24), 0, 0		//(1, 2.5)
	psq_l f6, 48(r24), 0, 0		//(100, -100)
	psq_l f7, 56(r24), 0, 0		//(40000, -40000)
	psq_l f8, 8(r24), 0, 0		//(0.5, 0.75)

	FILL_Q
	psq_st f2, 0(r21), 0, 1		//u8 , 300 saturates
	lwz r10, 0(r21)
	CHECK 23, r10, 0x01FFAAAA
	psq_st f3, 0(r21), 0, 1		//u8 , -5 -> 0
	lwz r10, 0(r21)
	CHECK 24, r10, 0x0002AAAA
	psq_st f4, 0(r21), 0, 2		//s8 saturates both ways
	lwz r10, 0(r21)
	CHECK 25, r10, 0x807FAAAA
	psq_st f5, 0(r21), 0, 5		//u16 * 2^4 (16, 40)
	lwz r10, 0(r21)
	CHECK 26, r10, 0x00100028
	psq_st f6, 0(r21), 0, 6		//s16 * 2^-1 (50, -50)
	lwz r10, 0(r21)
	CHECK 27, r10, 0x0032FFCE
	psq_st f7, 0(r21), 0, 4		//s16 saturates
	lwz r10, 0(r21)
	CHECK 28, r10, 0x7FFF8000
	psq_st f7, 0(r21), 0, 3		//u16 (40000 fits, -40000 -> 0)
	lwz r10, 0(r21)
	CHECK 29, r10, 0x9C400000
	psq_st f8, 4(r21), 0, 7		//f32 , no scale
	lwz r10, 4(r21)
	CHECK 30, r10, 0x3F000000
	lwz r10, 8(r21)
	CHECK 31, r10, 0x3F400000

	//w=1 stores one element
	FILL_Q
	psq_st f2, 0(r21), 1, 1
	lwz r10, 0(r21)
	CHECK 32, r10, 0x01AAAAAA
	psq_st f7, 4(r21), 1, 4
	lwz r10, 4(r21)
	CHECK 33, r10, 0x7FFFAAAA
	psq_st f8, 8(r21), 1, 0
	lwz r10, 8(r21)
	CHECK 34, r10, 0x3F000000
	lwz r10, 12(r21)
	CHECK 35, r10, 0xAAAAAAAA

	//update forms : ra = ea
	mr r25, r22
	psq_lu f1, 2(r25), 0, 2
	CHECK_PS 36, f1, 0xC3000000, 0x42FE0000
	subf r10, r22, r25
	CHECK 38, r10, 2
	//negative d12
	psq_l f1, -2(r25), 0, 1
	CHECK_PS 39, f1, 0x3F800000, 0x437F0000
	FILL_Q
	mr r25, r21
	psq_stu f5, 4(r25), 0, 5
	subf r10, r21, r25
	CHECK 41, r10, 4
	lwz r10, 4(r21)
	CHECK 42, r10, 0x00100028

	//indexed forms (w, i in bits 21-24)
	li r26, 4
	psq_lx f1, r23, r26, 0, 4
	CHECK_PS 43, f1, 0xC7000000, 0x46FFFE00
	psq_lx f1, r23, r26, 1, 3
	CHECK_PS 45, f1, 0x47000000, 0x3F800000		//u16 0x8000 , w=1
	//ra = 0 -> ea = rb
	psq_lx f1, 0, r23, 0, 3
	CHECK_PS 47, f1, 0x4591A000, 0x477FFF00
	mr r25, r22
	psq_lux f1, r25, r26, 0, 6
	CHECK_PS 49, f1, 0x41400000, 0x41A00000
	subf r10, r22, r25
	CHECK 51, r10, 4
	FILL_Q
	li r26, 8
	psq_stx f6, r21, r26, 0, 6
	lwz r10, 8(r21)
	CHECK 52, r10, 0x0032FFCE
	mr r25, r21
	psq_stux f4, r25, r26, 1, 2
	subf r10, r21, r25
	CHECK 53, r10, 8
	lwz r10, 8(r21)
	CHECK 54, r10, 0x8032FFCE

	TEST_END
