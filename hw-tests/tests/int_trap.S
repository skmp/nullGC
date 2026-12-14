//tw/twi that trap : program exception 0x700 , srr0 = the tw , srr1[14] (0x00020000) trap , msr bits saved
//ngc-no-oracle	//linux would deliver SIGTRAP , needs supervisor mode and the 0x700 vector
//expected values from the 750cl manual (tw/twi , program exception) , traps that should not fire are in int_cmp.S
//a handler copied to 0x80000700 logs srr0/srr1 , counts and returns to the next instruction
#include "test.h"

	TEST_BEGIN

	//vector at 0x00000700 , not 0xFFF00700
	mfmsr r20
	rlwinm r20, r20, 0, 26, 24
	mtmsr r20
	isync

	//install the handler
	LI32 r20, 0x80000700
	LI32 r21, h_start
	li r22, (h_end - h_start) / 4
	mtctr r22
1:	lwz r23, 0(r21)
	stw r23, 0(r20)
	dcbst 0, r20
	sync
	icbi 0, r20
	addi r20, r20, 4
	addi r21, r21, 4
	bdnz 1b
	sync
	isync

	mfmsr r31

	//first trap , srr0 / srr1 / msr restore
	li r30, 0
	li r28, 0
	li r29, 0
	li r12, 5
t_tw1:	tw 4, r12, r12
	CHECK 1, r30, 1
	LI32 r9, t_tw1
	CHECK_REG 2, r28, r9
	rlwinm r3, r29, 0, 11, 15
	T_CMP 3, 0x00020000
	andi. r3, r29, 0xFF73
	andi. r4, r31, 0xFF73
	li r5, 4
	bl t_check
	.set t_count, t_count + 1
	mfmsr r9
	CHECK_REG 5, r9, r31

	li r30, 0
	li r12, -1
t_twi1:	twi 16, r12, 1
	CHECK 6, r30, 1
	LI32 r9, t_twi1
	CHECK_REG 7, r28, r9

	//to bits : 16 lt , 8 gt , 4 eq , 2 lt unsigned , 1 gt unsigned
	.macro TW_T id, to, a, b, exp
	li r30, 0
	LI32 r12, \a
	LI32 r13, \b
	tw \to, r12, r13
	CHECK \id, r30, \exp
	.endm
	.macro TWI_T id, to, a, imm, exp
	li r30, 0
	LI32 r12, \a
	twi \to, r12, \imm
	CHECK \id, r30, \exp
	.endm

	//-1 vs 1 : signed lt , unsigned gt
	TW_T 10, 16, 0xFFFFFFFF, 1, 1
	TW_T 11, 8, 0xFFFFFFFF, 1, 0
	TW_T 12, 4, 0xFFFFFFFF, 1, 0
	TW_T 13, 2, 0xFFFFFFFF, 1, 0
	TW_T 14, 1, 0xFFFFFFFF, 1, 1
	TW_T 15, 31, 0xFFFFFFFF, 1, 1
	TW_T 16, 0, 0xFFFFFFFF, 1, 0
	TW_T 17, 12, 0xFFFFFFFF, 1, 0
	TW_T 18, 6, 0xFFFFFFFF, 1, 0
	TW_T 19, 9, 0xFFFFFFFF, 1, 1
	//5 vs 5 : eq
	TW_T 20, 4, 5, 5, 1
	TW_T 21, 16, 5, 5, 0
	TW_T 22, 8, 5, 5, 0
	TW_T 23, 2, 5, 5, 0
	TW_T 24, 1, 5, 5, 0
	TW_T 25, 27, 5, 5, 0
	TW_T 26, 20, 5, 5, 1
	//1 vs 2 : signed lt , unsigned lt
	TW_T 27, 16, 1, 2, 1
	TW_T 28, 2, 1, 2, 1
	TW_T 29, 8, 1, 2, 0
	TW_T 30, 1, 1, 2, 0
	TW_T 31, 13, 1, 2, 0
	//0x80000000 vs 0x7FFFFFFF : signed lt , unsigned gt
	TW_T 32, 16, 0x80000000, 0x7FFFFFFF, 1
	TW_T 33, 1, 0x80000000, 0x7FFFFFFF, 1
	TW_T 34, 8, 0x80000000, 0x7FFFFFFF, 0
	TW_T 35, 2, 0x80000000, 0x7FFFFFFF, 0
	//twi simm sign extends : -1 vs -1 is eq , not unsigned gt
	TWI_T 36, 4, 0xFFFFFFFF, -1, 1
	TWI_T 37, 1, 0xFFFFFFFF, -1, 0
	TWI_T 38, 16, 0xFFFFFFFF, 1, 1
	TWI_T 39, 1, 0xFFFFFFFF, 1, 1
	TWI_T 40, 8, 0xFFFFFFFF, 1, 0
	TWI_T 41, 2, 0, 0x7FFF, 1
	TWI_T 42, 0, 0, 0, 0
	//trap (tw 31,0,0) always
	li r30, 0
	trap
	CHECK 43, r30, 1

	//the handler ran w/o changing other state
	li r12, 0x55
	li r30, 0
	tw 4, r12, r12
	CHECK 44, r12, 0x55
	mfmsr r9
	CHECK_REG 45, r9, r31

	TEST_END

//copied to 0x80000700 , r27-r30 are its scratch
h_start:
	mfsrr0 r28
	mfsrr1 r29
	addi r30, r30, 1
	addi r27, r28, 4
	mtsrr0 r27
	rfi
h_end:
