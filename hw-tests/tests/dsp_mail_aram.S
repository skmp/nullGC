//dsp interface (0xCC005000 , 16 bit regs) : csr reset , rom boot handshake through the mailboxes ,
//aram dma round trip , ARINT -> pi dsp cause -> external exception
//no oracle (gc hardware) , expected values from public dsp interface descriptions (yagcd) and what
//the libogc/sdk boot code waits for :
//  csr bit 0 resets the dsp and reads 1 until the reset is done , bit 2 halts it , bit 11 selects
//  the rom boot loader , bits 3/5/7 are interrupt status (write 1 to clear) w/ masks in 4/6/8 ,
//  bit 9 reads 1 while an aram dma runs
//  mailbox hi halves : bit 15 = mail valid , reading the dsp->cpu lo half takes the mail ,
//  the cpu->dsp valid bit drops once the dsp read the mail
//  the dsp rom loader , started from reset w/ bit 11 set , mails 0x8071FEED and then takes
//  (0x80F3xxxx command , value) pairs
//  aram dma : main memory address 0x20 , aram address 0x24 , count 0x28 (bit 31 = aram -> main memory) ,
//  writing the count lo half starts it , ARINT when done , count reads 0 after
//real hardware notes : not run on a console yet ; aram 0x8000.. is scratch (libogc keeps 0..0x4000)
//ngc-no-oracle
#include "test.h"

#define DSP 0xCC005000
#define CMB_HI 0x00
#define DMB_HI 0x04
#define DMB_LO 0x06
#define CSR 0x0A
#define AR_MODE 0x16
#define AR_MM 0x20
#define AR_AR 0x24
#define AR_CNT 0x28

#define C_RES 0x0001
#define C_HALT 0x0004
#define C_ARINT 0x0020
#define C_ARMSK 0x0040
#define C_DMA 0x0200
#define C_BOOTROM 0x0800
#define C_ACK 0x00A8

#define PI 0xCC003000
#define PI_DSP 0x40

#define BUF_A 0x80100000
#define BUF_B 0x80100400
#define BUF_PA 0x00100000
#define BUF_LEN 0x400
#define ARAM_AT 0x8000

	T_EXC_STUB 0x500

	//r3 <- csr
	.macro CSR_RD
	lhz r3, CSR(r31)
	.endm

	//waits while (csr & \m) != 0 , r12 = iterations left (0 = timed out)
	.macro WAIT_CSR_CLR m
	LI32 r12, 200000
1:	lhz r3, CSR(r31)
	andi. r3, r3, \m
	beq 2f
	addic. r12, r12, -1
	bne 1b
2:
	.endm

	//waits while bit 15 of the 16 bit reg at \off is \v (0/1) , r12 = iterations left
	.macro WAIT_MB off, v
	LI32 r12, 200000
1:	lhz r3, \off(r31)
	rlwinm r3, r3, 17, 31, 31
	cmpwi r3, \v
	bne 2f
	addic. r12, r12, -1
	bne 1b
2:
	.endm

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, DSP
	LI32 r30, PI
	T_EXC_ARM 0x500
	li r9, 0
	stw r9, 4(r30)

	//reset , halted , rom boot selected : RES drops by itself
	li r9, C_BOOTROM | C_HALT | C_RES | C_ACK
	sth r9, CSR(r31)
	WAIT_CSR_CLR C_RES
	cmpwi r12, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 1, r9, 1
	CSR_RD
	andi. r9, r3, 0x0C07
	CHECK 2, r9, C_BOOTROM | C_HALT
	//no mail from a dsp in reset
	lhz r9, DMB_HI(r31)
	andi. r9, r9, 0x8000
	CHECK 3, r9, 0

	//unhalt : the rom loader mails 0x8071FEED
	li r9, C_BOOTROM
	sth r9, CSR(r31)
	WAIT_MB DMB_HI, 0
	cmpwi r12, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 4, r9, 1
	lwz r9, DMB_HI(r31)
	CHECK 5, r9, 0x8071FEED
	//read : not valid any more
	lhz r9, DMB_HI(r31)
	andi. r9, r9, 0x8000
	CHECK 6, r9, 0
	//it takes a command + value pair (dram length 0 , harmless)
	LI32 r9, 0x80F3B002
	stw r9, CMB_HI(r31)
	WAIT_MB CMB_HI, 1
	mr r9, r12
	cmpwi r9, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 7, r9, 1
	li r9, 0
	stw r9, CMB_HI(r31)
	WAIT_MB CMB_HI, 1
	cmpwi r12, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 8, r9, 1

	//halt + reset again
	li r9, C_BOOTROM | C_HALT | C_RES | C_ACK
	sth r9, CSR(r31)
	WAIT_CSR_CLR C_RES

	//aram ready
	lhz r9, AR_MODE(r31)
	andi. r9, r9, 1
	CHECK 9, r9, 1

	//pattern in A , B cleared , both written back to memory
	LI32 r10, BUF_A
	LI32 r11, BUF_B
	LI32 r16, 0x11223300
	li r14, 0
	li r15, 0
1:	add r3, r16, r14
	stwx r3, r10, r14
	stwx r15, r11, r14
	addi r14, r14, 4
	cmpwi r14, BUF_LEN
	blt 1b
	li r14, 0
1:	dcbf r10, r14
	dcbf r11, r14
	addi r14, r14, 32
	cmpwi r14, BUF_LEN
	blt 1b
	sync

	//main memory -> aram : busy right after the start , then ARINT , count 0
	LI32 r9, BUF_PA
	stw r9, AR_MM(r31)
	LI32 r9, ARAM_AT
	stw r9, AR_AR(r31)
	li r9, BUF_LEN
	stw r9, AR_CNT(r31)
	CSR_RD
	andi. r9, r3, C_DMA
	CHECK 10, r9, C_DMA
	WAIT_CSR_CLR C_DMA
	cmpwi r12, 0
	li r9, 0
	beq 1f
	li r9, 1
1:	CHECK 11, r9, 1
	CSR_RD
	andi. r9, r3, C_ARINT
	CHECK 12, r9, C_ARINT
	lwz r9, AR_CNT(r31)
	CHECK 13, r9, 0
	li r9, C_BOOTROM | C_HALT | C_ARINT
	sth r9, CSR(r31)
	CSR_RD
	andi. r9, r3, C_ARINT
	CHECK 14, r9, 0

	//aram -> main memory into B , compare
	LI32 r9, BUF_PA + BUF_LEN
	stw r9, AR_MM(r31)
	LI32 r9, ARAM_AT
	stw r9, AR_AR(r31)
	LI32 r9, 0x80000000 | BUF_LEN
	stw r9, AR_CNT(r31)
	WAIT_CSR_CLR C_DMA
	li r14, 0
1:	dcbi r11, r14
	addi r14, r14, 32
	cmpwi r14, BUF_LEN
	blt 1b
	sync
	li r14, 0
	li r9, 0
1:	lwzx r3, r11, r14
	add r4, r16, r14
	cmpw r3, r4
	beq 2f
	addi r9, r9, 1
2:	addi r14, r14, 4
	cmpwi r14, BUF_LEN
	blt 1b
	CHECK 15, r9, 0
	li r9, C_BOOTROM | C_HALT | C_ARINT
	sth r9, CSR(r31)

	//ARINT unmasked -> pi dsp cause -> external exception
	li r9, PI_DSP
	stw r9, 4(r30)
	li r9, C_BOOTROM | C_HALT | C_ARMSK
	sth r9, CSR(r31)
	T_EE_ON
	LI32 r9, BUF_PA
	stw r9, AR_MM(r31)
	LI32 r9, ARAM_AT
	stw r9, AR_AR(r31)
	li r9, 32
	stw r9, AR_CNT(r31)
	LI32 r12, 200000
1:	T_EXC_COUNT r9, 0x500
	cmpwi r9, 0
	bne 2f
	addic. r12, r12, -1
	bne 1b
2:	T_EE_OFF
	T_EXC_COUNT r9, 0x500
	CHECK 16, r9, 1
	//a level : still there until the dsp interface acks it
	lwz r9, 0(r30)
	andi. r9, r9, PI_DSP
	CHECK 17, r9, PI_DSP
	li r9, C_BOOTROM | C_HALT | C_ARMSK | C_ARINT
	sth r9, CSR(r31)
	lwz r9, 0(r30)
	andi. r9, r9, PI_DSP
	CHECK 18, r9, 0

	li r9, 0
	stw r9, 4(r30)
	li r9, C_BOOTROM | C_HALT
	sth r9, CSR(r31)

	TEST_END
