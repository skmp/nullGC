//branches, lr/ctr and cr logic, only ops the interpreter has today
//known phase 2 cpu bugs are marked "bug:"
#include "test.h"

	TEST_BEGIN

	//b forward / backward
	li r10, 1
	b 1f
	li r10, 2
1:	CHECK 1, r10, 1
	li r10, 0
	li r11, 1
2:	add r10, r10, r11
	addi r11, r11, 1
	cmpwi r11, 10
	ble 2b
	CHECK 2, r10, 55

	//bl / blr, lr = address after bl
	li r10, 0
	bl sub_set
	CHECK 3, r10, 0x55
	bl 3f
3:	mflr r10
	LI32 r11, 3b
	CHECK_REG 4, r10, r11

	//mtlr / mtctr round trip
	LI32 r12, 0xCAFEBABE
	mtlr r12
	mflr r10
	CHECK 5, r10, 0xCAFEBABE
	mtctr r12
	mfctr r10
	CHECK 6, r10, 0xCAFEBABE

	//bdnz loop
	li r10, 0
	li r0, 5
	mtctr r0
4:	addi r10, r10, 1
	bdnz 4b
	CHECK 7, r10, 5
	mfctr r10
	CHECK 8, r10, 0

	//bdnz falls through without touching anything else
	li r0, 1
	mtctr r0
	li r10, 1
	bdnz 5f
	li r10, 2
5:	CHECK 9, r10, 2

	//bdz taken when ctr hits 0
	li r0, 1
	mtctr r0
	li r10, 0
	bdz 6f
	li r10, 1
6:	CHECK 10, r10, 0			//bug: bdz tests ctr!=0

	//conditional branches, taken and not taken
	li r12, 3
	cmpwi r12, 3
	li r10, 0
	beq 7f
	ori r10, r10, 1
7:	bne 8f
	ori r10, r10, 2
8:	blt 9f
	ori r10, r10, 4
9:	bgt 10f
	ori r10, r10, 8
10:	bge 11f
	ori r10, r10, 16
11:	ble 12f
	ori r10, r10, 32
12:	CHECK 11, r10, 2|4|8

	cmpwi cr3, r12, 4
	li r10, 0
	blt cr3, 13f
	ori r10, r10, 1
13:	bgt cr3, 14f
	ori r10, r10, 2
14:	CHECK 12, r10, 2

	//bdnzt / bdnzf: ctr and condition together
	li r0, 3
	mtctr r0
	cmpwi r12, 3
	li r10, 0
15:	addi r10, r10, 1
	bdnzt eq, 15b
	CHECK 13, r10, 3
	li r0, 3
	mtctr r0
	cmpwi r12, 3
	li r10, 0
16:	addi r10, r10, 1
	bdnzf eq, 16b
	CHECK 14, r10, 1

	//conditional blr
	li r9, 0
	bl sub_cond
	CHECK 15, r10, 1
	li r9, 1
	bl sub_cond
	CHECK 16, r10, 2

	//bcl not taken still sets lr
	li r0, 0
	mtlr r0
	cmpwi r12, 3
	bnel 17f
17:	mflr r10
	LI32 r11, 17b
	CHECK_REG 17, r10, r11		//bug: lr only set when taken

	//blrl: target is the old lr, lr becomes the next address
	LI32 r0, sub_set
	mtlr r0
	li r10, 0
	blrl
	CHECK 18, r10, 0x55

	//cr logic, checked through branches
	crset 4*cr1+lt
	crclr 4*cr1+gt
	crset 4*cr1+eq
	crclr 4*cr1+so
	CHECK_CR 19, cr1, 10
	crxor 4*cr2+lt, 4*cr1+lt, 4*cr1+eq
	crand 4*cr2+gt, 4*cr1+lt, 4*cr1+eq
	cror 4*cr2+eq, 4*cr1+gt, 4*cr1+so
	crnor 4*cr2+so, 4*cr1+gt, 4*cr1+so
	CHECK_CR 20, cr2, 5
	crandc 4*cr3+lt, 4*cr1+lt, 4*cr1+gt
	crnand 4*cr3+gt, 4*cr1+lt, 4*cr1+eq
	creqv 4*cr3+eq, 4*cr1+gt, 4*cr1+so
	crorc 4*cr3+so, 4*cr1+gt, 4*cr1+lt
	CHECK_CR 21, cr3, 10
	mcrf cr4, cr1
	CHECK_CR 22, cr4, 10
	mcrf cr0, cr2
	CHECK_CR 23, cr0, 5

	TEST_END

sub_set:
	li r10, 0x55
	blr

sub_cond:
	li r10, 1
	cmpwi r9, 0
	beqlr
	li r10, 2
	blr
