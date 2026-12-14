//ai dma through the dsp interface (0xCC005030..0x3A) : AIDINT when a buffer starts , buffer period vs
//the time base at both dma rates , stop , AIDINT -> pi dsp cause -> external exception
//no oracle (gc hardware) , expected values from public dsp/ai register descriptions (yagcd) and the
//libogc audio code :
//  0x30/0x32 start address (32 byte aligned) , 0x36 bit 15 enable + length in 32 byte blocks ,
//  0x3A blocks left ; the dma latches start/length when a buffer starts and raises AIDINT (csr bit 3 ,
//  write 1 to clear , mask bit 4) so the next buffer can be set up while this one plays ,
//  at the end it starts over from the (maybe new) registers
//  a block is 8 stereo 16 bit frames ; AICR bit 6 picks the dma rate (0 = 48 khz , 1 = 32 khz)
//  a 4 block buffer (32 frames) lasts 27000 tb ticks at 48 khz , 40500 at 32 khz (tb = 40.5 mhz) ,
//  measured between two buffer starts in the steady state (the dma may read ahead of the dac)
//real hardware notes : not run on a console yet
//ngc-no-oracle
#include "test.h"

#define DSP 0xCC005000
#define CSR 0x0A
#define AID_HI 0x30
#define AID_CTL 0x36
#define AID_LEFT 0x3A
#define C_HALT 0x0004
#define C_AIDINT 0x0008
#define C_AIDMSK 0x0010
#define C_BOOTROM 0x0800
#define C_BASE (C_BOOTROM | C_HALT)

#define AI 0xCC006C00
#define AFR 0x40

#define PI 0xCC003000
#define PI_DSP 0x40

#define BUF 0x80100000
#define BUF_PA 0x00100000
#define BLOCKS 4

	T_EXC_STUB 0x500

	//waits for AIDINT , acks it , r12 = iterations left (0 = timed out) , r21 = tbl when seen
	.macro WAIT_AID
	LI32 r12, 2000000
1:	lhz r3, CSR(r31)
	andi. r3, r3, C_AIDINT
	bne 2f
	addic. r12, r12, -1
	bne 1b
2:	mftb r21
	li r3, C_BASE | C_AIDINT
	sth r3, CSR(r31)
	.endm

	//r9 <- 1 if \lo <= r9 < \lo+2000
	.macro IN_RANGE lo
	LI32 r3, \lo
	subf r9, r3, r9
	cmplwi r9, 2000
	li r9, 0
	bge 1f
	li r9, 1
1:
	.endm

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, DSP
	LI32 r30, PI
	LI32 r29, AI
	T_EXC_ARM 0x500
	li r9, 0
	stw r9, 4(r30)
	li r9, 0
	sth r9, AID_CTL(r31)
	li r9, C_BASE | C_AIDINT
	sth r9, CSR(r31)
	//48 khz dma
	lwz r9, 0(r29)
	rlwinm r9, r9, 0, 26, 24
	stw r9, 0(r29)

	//a ramp , written back to memory
	LI32 r10, BUF
	li r14, 0
1:	sthx r14, r10, r14
	addi r14, r14, 2
	cmpwi r14, BLOCKS * 32
	blt 1b
	li r14, 0
1:	dcbf r10, r14
	addi r14, r14, 32
	cmpwi r14, BLOCKS * 32
	blt 1b
	sync

	//programmed , not enabled : nothing
	LI32 r9, BUF_PA
	stw r9, AID_HI(r31)
	lwz r9, AID_HI(r31)
	CHECK 1, r9, BUF_PA
	li r9, BLOCKS
	sth r9, AID_CTL(r31)
	lhz r9, CSR(r31)
	andi. r9, r9, C_AIDINT
	CHECK 2, r9, 0

	//enable : the first buffer starts , AIDINT
	li r9, BLOCKS
	ori r9, r9, 0x8000
	sth r9, AID_CTL(r31)
	WAIT_AID
	cmpwi r12, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 3, r9, 1
	lhz r9, AID_LEFT(r31)
	cmplwi r9, BLOCKS
	li r9, 0
	bgt 1f
	li r9, 1
1:	CHECK 4, r9, 1
	lhz r9, AID_CTL(r31)
	CHECK 5, r9, 0x8000 + BLOCKS

	//steady state buffer period , 48 khz
	WAIT_AID
	mr r22, r21
	WAIT_AID
	subf r9, r22, r21
	IN_RANGE 26000
	CHECK 6, r9, 1

	//32 khz
	lwz r9, 0(r29)
	ori r9, r9, AFR
	stw r9, 0(r29)
	WAIT_AID
	WAIT_AID
	mr r22, r21
	WAIT_AID
	subf r9, r22, r21
	IN_RANGE 39500
	CHECK 7, r9, 1

	//stopped : no more buffers
	li r9, BLOCKS
	sth r9, AID_CTL(r31)
	li r9, C_BASE | C_AIDINT
	sth r9, CSR(r31)
	mftb r22
1:	mftb r3
	subf r3, r22, r3
	cmplwi r3, 60000
	blt 1b
	lhz r9, CSR(r31)
	andi. r9, r9, C_AIDINT
	CHECK 8, r9, 0

	//AIDINT unmasked -> pi dsp cause -> external exception
	li r9, PI_DSP
	stw r9, 4(r30)
	li r9, C_BASE | C_AIDMSK
	sth r9, CSR(r31)
	T_EE_ON
	li r9, BLOCKS
	ori r9, r9, 0x8000
	sth r9, AID_CTL(r31)
	LI32 r12, 2000000
1:	T_EXC_COUNT r9, 0x500
	cmpwi r9, 0
	bne 2f
	addic. r12, r12, -1
	bne 1b
2:	T_EE_OFF
	T_EXC_COUNT r9, 0x500
	CHECK 9, r9, 1
	lwz r9, 0(r30)
	andi. r9, r9, PI_DSP
	CHECK 10, r9, PI_DSP
	li r9, BLOCKS
	sth r9, AID_CTL(r31)
	li r9, C_BASE | C_AIDMSK | C_AIDINT
	sth r9, CSR(r31)
	lwz r9, 0(r30)
	andi. r9, r9, PI_DSP
	CHECK 11, r9, 0

	li r9, 0
	stw r9, 4(r30)
	li r9, C_BASE
	sth r9, CSR(r31)
	lwz r9, 0(r29)
	rlwinm r9, r9, 0, 26, 24
	stw r9, 0(r29)

	TEST_END
