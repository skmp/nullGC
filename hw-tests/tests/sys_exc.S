//exceptions end to end , supervisor : sc , program (tw/twi , privileged ops in user mode) ,
//fp unavailable + resume , decrementer (firing , held while ee=0 , mtmsr/rfi enabling ee) , rfi
//no oracle (needs supervisor + the exception vectors) , expected values from the 750cl user manual
//(exception chapter : srr0/srr1/msr per exception , srr1 = msr 16-23,25-27,30-31 + reason bits ,
//new msr keeps me/ip/ile only) and the ppc programming environments manual (rfi , mtmsr , dec)
//ngc-no-oracle
#include "test.h"

#define MSR_EE 0x8000
#define MSR_PR 0x4000
#define MSR_FP 0x2000
#define MSR_KEPT 0x00011040	//ile me ip , kept on an exception
#define SRR1_MSR 0xFF73	//msr bits saved in srr1
#define PROG_TRAP 0x00020000
#define PROG_PRIV 0x00040000

//handlers run in real mode at the physical address of the code , only relative branches
//and registers : r20 count , r21 srr0 , r22 srr1 , r23 msr , r24 vector , r26 dec , r28 |= srr1 (program)
//r27 != 0 : the dec handler re arms dec to 0x7FFFFFFF

	.macro H_ENTRY vec
	mfsrr0 r21
	mfsrr1 r22
	mfmsr r23
	li r24, \vec
	addi r20, r20, 1
	.endm

	.text
//program : skip the faulting instruction
h_prog:
	H_ENTRY 0x700
	or r28, r28, r22
	addi r25, r21, 4
	mtsrr0 r25
	rfi
//fp unavailable : turn fp on and retry
h_fpu:
	H_ENTRY 0x800
	ori r25, r22, MSR_FP
	mtsrr1 r25
	rfi
//decrementer
h_dec:
	H_ENTRY 0x900
	mfdec r26
	cmpwi cr7, r27, 0
	beq cr7, 1f
	lis r25, 0x7FFF
	ori r25, r25, 0xFFFF
	mtdec r25
1:	rfi
//system call : back to supervisor (clears pr)
h_sc:
	H_ENTRY 0xC00
	rlwinm r25, r22, 0, 18, 16
	mtsrr1 r25
	rfi

//r9 handler , r10 vector : vector <- ba (physical handler address) , flushed to memory
install:
	clrlwi r3, r9, 6
	oris r3, r3, 0x4800
	ori r3, r3, 2
	oris r4, r10, 0x8000
	stw r3, 0(r4)
	dcbst 0, r4
	sync
	icbi 0, r4
	sync
	isync
	blr

	TEST_BEGIN

	//r31 = supervisor msr , ee and ip off
	mfmsr r31
	rlwinm r31, r31, 0, 17, 15
	rlwinm r31, r31, 0, 26, 24
	mtmsr r31
	isync
	li r27, 1
	LI32 r9, h_prog
	li r10, 0x700
	bl install
	LI32 r9, h_fpu
	li r10, 0x800
	bl install
	LI32 r9, h_dec
	li r10, 0x900
	bl install
	LI32 r9, h_sc
	li r10, 0xC00
	bl install
	//r30 = srr1 for an exception from r31 , r29 = msr in a handler
	andi. r30, r31, SRR1_MSR
	LI32 r29, MSR_KEPT
	and r29, r31, r29

	//sc : srr0 = next instruction , no reason bits
	li r20, 0
	sc
1:	CHECK 1, r20, 1
	CHECK 2, r24, 0xC00
	LI32 r9, 1b
	CHECK_REG 3, r21, r9
	CHECK_REG 4, r22, r30
	CHECK_REG 5, r23, r29
	mfmsr r9
	CHECK_REG 6, r9, r31

	//tw/twi : srr0 = the trap , srr1 trap bit
	li r20, 0
	li r28, 0
	li r9, 5
2:	tw 4, r9, r9
	CHECK 7, r20, 1
	CHECK 8, r24, 0x700
	LI32 r9, 2b
	CHECK_REG 9, r21, r9
	oris r9, r30, PROG_TRAP >> 16
	CHECK_REG 10, r22, r9
	CHECK_REG 11, r23, r29
	li r9, 5
	tw 8, r9, r9
	CHECK 12, r20, 1
	twi 31, r9, 0
	CHECK 13, r20, 2
	twi 2, r9, 4
	CHECK 14, r20, 2
	twi 12, r9, 5
	CHECK 15, r20, 3
	mfmsr r9
	CHECK_REG 16, r9, r31

	//fp unavailable : srr0 = the fp op , retried after the handler sets fp
	LI32 r9, fdata
	lfd f2, 0(r9)
	li r0, 0
	stw r0, 8(r9)
	stw r0, 12(r9)
	li r20, 0
	rlwinm r11, r31, 0, 19, 17
	mtmsr r11
	isync
3:	fmr f1, f2
	CHECK 17, r20, 1
	CHECK 18, r24, 0x800
	LI32 r9, 3b
	CHECK_REG 19, r21, r9
	andi. r9, r11, SRR1_MSR
	CHECK_REG 20, r22, r9
	mfmsr r9
	CHECK_REG 21, r9, r31
	LI32 r9, fdata
	stfd f1, 8(r9)
	lwz r10, 8(r9)
	CHECK 22, r10, 0x3FF80000
	lwz r10, 12(r9)
	CHECK 23, r10, 0x12345678

	//dec : counts down to -1 w/ ee on , taken in the spin loop
	li r20, 0
	li r0, 2000
	mtdec r0
	ori r11, r31, MSR_EE
	mtmsr r11
	LI32 r10, 1000000
	mtctr r10
4:	cmpwi r20, 0
	bne 5f
	bdnz 4b
5:	mtmsr r31
	isync
	CHECK 24, r20, 1
	CHECK 25, r24, 0x900
	andi. r9, r11, SRR1_MSR
	CHECK_REG 26, r22, r9
	CHECK_REG 27, r23, r29
	//srr0 is one of the 3 loop instructions
	LI32 r9, 4b
	subf r9, r9, r21
	li r10, 0
	cmplwi r9, 12
	bge 6f
	li r10, 1
6:	CHECK 28, r10, 1
	//dec in the handler went negative (msb set)
	rlwinm r10, r26, 1, 31, 31
	CHECK 29, r10, 1
	//re armed
	mfdec r10
	rlwinm r10, r10, 1, 31, 31
	CHECK 30, r10, 0

	//dec reaching -1 w/ ee off is held , mtmsr setting ee takes it before the next instruction
	li r20, 0
	li r0, 100
	mtdec r0
7:	mfdec r10
	cmpwi r10, 0
	bge 7b
	li r0, 200
	mtctr r0
8:	bdnz 8b
	CHECK 31, r20, 0
	ori r11, r31, MSR_EE
	mtmsr r11
9:	nop
	nop
	mtmsr r31
	isync
	CHECK 32, r20, 1
	//there or at one of the next two ops (a wii takes it one or two behind the mtmsr w/o an isync)
	LI32 r9, 9b
	subf r9, r9, r21
	li r10, 0
	cmplwi r9, 8
	ble 7f
	mr r10, r9
7:	CHECK 33, r10, 0

	//mtdec changing msb 0 -> 1 requests a dec exception too (pem , decrementer)
	//here the handler leaves dec alone (r27 = 0) , dec stays negative
	li r27, 0
	li r20, 0
	lis r0, 0x7FFF
	mtdec r0
	li r0, -1
	mtdec r0
	ori r11, r31, MSR_EE
	mtmsr r11
10:	nop
	nop
	mtmsr r31
	isync
	CHECK 34, r20, 1
	//there or at one of the next two ops (a wii takes it one or two behind the mtmsr w/o an isync)
	LI32 r9, 10b
	subf r9, r9, r21
	li r10, 0
	cmplwi r9, 8
	ble 7f
	mr r10, r9
7:	CHECK 35, r10, 0
	//msb 1 -> 1 , no request
	li r0, -5
	mtdec r0
	mtmsr r11
	nop
	nop
	mtmsr r31
	isync
	CHECK 36, r20, 1
	li r27, 1
	lis r0, 0x7FFF
	mtdec r0

	//rfi : npc = srr0 & ~3 , msr <- srr1
	li r20, 0x55
	LI32 r9, 11f+3
	mtsrr0 r9
	rlwinm r10, r31, 0, 19, 17
	mtsrr1 r10
	rfi
	li r20, 0x99
11:	mfmsr r11
	mtmsr r31
	isync
	CHECK 37, r20, 0x55
	CHECK_REG 38, r11, r10

	//rfi setting ee w/ a dec pending : taken at the rfi target
	li r0, 50
	mtdec r0
12:	mfdec r10
	cmpwi r10, 0
	bge 12b
	li r20, 0
	LI32 r9, 13f
	mtsrr0 r9
	ori r10, r31, MSR_EE
	mtsrr1 r10
	rfi
	li r20, 0x99
13:	nop
	mtmsr r31
	isync
	CHECK 39, r20, 1
	CHECK 40, r24, 0x900
	LI32 r9, 13b
	CHECK_REG 41, r21, r9
	andi. r9, r10, SRR1_MSR
	CHECK_REG 42, r22, r9

	//user mode : privileged ops raise program (priv) , rd untouched , user sprs work , sc returns
	li r20, 0
	li r28, 0
	li r11, 0x77
	li r12, 0x66
	CLR_XER
	LI32 r9, 14f
	mtsrr0 r9
	ori r10, r31, MSR_PR
	mtsrr1 r10
	rfi
14:	mfmsr r11
	mtspr 272, r9	//sprg0
	mfspr r12, 26	//srr0
	mtdec r9
	mtmsr r9
	rfi
	mfspr r13, 920	//hid2
	mtspr 921, r9	//wpar
	mtspr 912, r9	//gqr0
	mtspr 284, r9	//tbl
	li r0, 0x1234
	mtlr r0
	mflr r14
	mtspr 1, r0
	mfxer r15
	mftb r16
	sc
	CHECK 43, r20, 11
	CHECK 44, r24, 0xC00
	CHECK 45, r11, 0x77
	CHECK 46, r12, 0x66
	CHECK 47, r14, 0x1234
	rlwinm r15, r15, 0, 25, 31
	CHECK 48, r15, 0x34
	andi. r9, r10, SRR1_MSR
	oris r9, r9, PROG_PRIV >> 16
	CHECK_REG 49, r28, r9
	mfmsr r9
	CHECK_REG 50, r9, r31
	CLR_XER

	TEST_END

	.data
	.balign 8
fdata:
	.long 0x3FF80000, 0x12345678, 0, 0
