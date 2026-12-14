//dvd interface w/ no disc : cover state , DISR masks and write 1 to clear status , commands that need
//no media (inquiry) complete w/ TCINT , media commands fail w/ DEINT , request error reports the
//no disc state , break , DEINT -> pi -> external exception , command timing (TSTART stays up)
//no oracle (gc hardware) , expected values from public di register / drive command descriptions
//(yagcd) and scsi sense codes : no disc = status 1 (cover open) , key 2 asc 0x3A (medium not present)
//real hardware notes : the inquiry reply (revision/date) is nullGC's chosen drive , checks 9/10 are
//nullGC only ; on a console run it w/ the lid open and the drive out of reset (a dol loader leaves it so)
//ngc-no-oracle
#include "test.h"

#define DI 0xCC006000
#define SR 0x00
#define CVR 0x04
#define CMD0 0x08
#define CMD1 0x0C
#define CMD2 0x10
#define MAR 0x14
#define LEN 0x18
#define CR 0x1C
#define IMM 0x20
#define PI 0xCC003000
#define INTSR 0x00
#define INTMR 0x04
#define PI_DI 0x04

	T_EXC_STUB 0x500

	//r31 = di , start a command : cmd0 , dma (1) or immediate (0) , r28 = buffer
	.macro DI_CMD c0, c1, c2, dma
	LI32 r3, \c0
	stw r3, CMD0(r31)
	LI32 r3, \c1
	stw r3, CMD1(r31)
	LI32 r3, \c2
	stw r3, CMD2(r31)
	stw r28, MAR(r31)
	li r3, 0x20
	stw r3, LEN(r31)
	li r3, 1 + 2 * \dma
	stw r3, CR(r31)
	.endm

	//wait for TSTART to drop
	.macro DI_WAIT
1:	lwz r3, CR(r31)
	andi. r3, r3, 1
	bne 1b
	.endm

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, DI
	LI32 r30, PI
	LI32 r28, di_buf
	T_EXC_ARM 0x500
	li r3, 0
	stw r3, INTMR(r30)
	//clean di status , all masks off
	li r3, 0x54
	stw r3, SR(r31)
	li r3, 4
	stw r3, CVR(r31)

	//no disc : cover open
	lwz r9, CVR(r31)
	CHECK 1, r9, 1
	//cvr mask reads back next to the state bit
	li r9, 2
	stw r9, CVR(r31)
	lwz r9, CVR(r31)
	CHECK 2, r9, 3
	li r9, 0
	stw r9, CVR(r31)
	lwz r9, CVR(r31)
	CHECK 3, r9, 1

	//DISR masks read back , no status
	li r9, 0x2A
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 4, r9, 0x2A
	li r9, 0
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 5, r9, 0

	//inquiry : works w/o a disc , the drive answers by dma
	li r9, -1
	stw r9, 0(r28)
	stw r9, 4(r28)
	DI_CMD 0x12000000, 0, 0x20, 1
	//the command takes time : still running right after the start
	lwz r9, CR(r31)
	CHECK 6, r9, 3
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 7, r9, 0x10
	lwz r9, LEN(r31)
	CHECK 8, r9, 0
	lwz r9, 0(r28)
	CHECK 9, r9, 0x00020000
	lwz r9, 4(r28)
	CHECK 10, r9, 0x20010608
	//dma moved mar past the buffer
	lwz r9, MAR(r31)
	LI32 r10, di_buf + 0x20
	clrlwi r10, r10, 6
	CHECK_REG 11, r9, r10
	//write 0 keeps the status , 1 clears it
	li r9, 0
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 12, r9, 0x10
	li r9, 0x10
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 13, r9, 0

	//read disc id w/o a disc : device error , no transfer complete
	li r9, -1
	stw r9, 0(r28)
	DI_CMD 0xA8000040, 0, 0x20, 1
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 14, r9, 0x04
	lwz r9, 0(r28)
	CHECK 15, r9, 0xFFFFFFFF
	//request error (immediate) : cover open , medium not present
	DI_CMD 0xE0000000, 0, 0, 0
	DI_WAIT
	lwz r9, IMM(r31)
	CHECK 16, r9, 0x01023A00
	li r9, 0x04
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 17, r9, 0x10

	//DEINT w/ its mask -> pi di bit -> external exception once ee is on
	li r9, 0x10
	stw r9, SR(r31)
	li r9, 0x02
	stw r9, SR(r31)
	li r9, PI_DI
	stw r9, INTMR(r30)
	DI_CMD 0xAB000000, 0, 0, 0
	DI_WAIT
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_DI
	CHECK 18, r9, PI_DI
	T_EXC_COUNT r9, 0x500
	CHECK 19, r9, 0
	T_EE_ON
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 20, r9, 1
	//ack at the di drops the line
	li r9, 0x06
	stw r9, SR(r31)
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_DI
	CHECK 21, r9, 0
	T_EE_ON
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 22, r9, 1
	T_EE_OFF
	li r9, 0
	stw r9, SR(r31)
	stw r9, INTMR(r30)

	//break : the inquiry in flight is dropped , BRKINT , no TCINT later
	li r9, -1
	stw r9, 0(r28)
	DI_CMD 0x12000000, 0, 0x20, 1
	li r9, 1
	stw r9, SR(r31)
	lwz r9, CR(r31)
	andi. r9, r9, 1
	CHECK 23, r9, 0
	//wait well past a command time (~1 ms)
	LI32 r9, 200000
	mtctr r9
2:	bdnz 2b
	lwz r9, SR(r31)
	CHECK 24, r9, 0x40
	lwz r9, 0(r28)
	CHECK 25, r9, 0xFFFFFFFF
	li r9, 0x40
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 26, r9, 0

	//unknown command : device error
	DI_CMD 0xFE000000, 0, 0, 0
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 27, r9, 0x04
	li r9, 0x04
	stw r9, SR(r31)

	TEST_END

	.bss
	.balign 32
di_buf:
	.space 0x40
