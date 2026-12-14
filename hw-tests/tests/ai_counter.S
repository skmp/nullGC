//audio interface (0xCC006C00 , 32 bit regs) : the sample counter AISCNT vs the time base at both
//stream rates , play/stop , SCRESET , AIIT match -> AIINT -> pi ai cause -> external exception ,
//AIINTVLD hold , masked match
//no oracle (gc hardware) , expected values from public ai register descriptions (yagcd) and the
//libogc audio code (AISFR 0 = 32 khz , 1 = 48 khz ; AIINT is write 1 to clear) :
//  AICR bit 0 play (the counter runs) , 1 stream rate , 2 AIINT mask , 3 AIINT , 4 AIINTVLD
//  (AIINT holds , matches ignored) , 5 SCRESET (counter = 0) , 6 dma rate
//  the time base runs at bus/4 = 40.5 mhz : 843.75 ticks a 48 khz sample , 1265.625 at 32 khz ,
//  so 96 samples at 48 khz and 64 at 32 khz are both 81000 ticks (checked to +-1000)
//real hardware notes : not run on a console yet ; the counter runs w/o a disc stream
//ngc-no-oracle
#include "test.h"

#define AI 0xCC006C00
#define CR 0x00
#define SCNT 0x08
#define IT 0x0C

#define PSTAT 0x01
#define AISFR 0x02
#define AIINTMSK 0x04
#define AIINT 0x08
#define AIINTVLD 0x10
#define SCRESET 0x20

#define PI 0xCC003000
#define PI_AI 0x20

	T_EXC_STUB 0x500

	//waits until AISCNT - r20 >= 0 (signed) , r12 = iterations left (0 = timed out)
	.macro WAIT_CNT
	LI32 r12, 2000000
1:	lwz r3, SCNT(r31)
	subf r3, r20, r3
	cmpwi r3, 0
	bge 2f
	addic. r12, r12, -1
	bne 1b
2:
	.endm

	//r9 <- ticks for \n samples , counted from a counter step
	.macro MEASURE n
	lwz r20, SCNT(r31)
	addi r20, r20, 1
	WAIT_CNT
	mftb r21
	addi r20, r20, \n
	WAIT_CNT
	mftb r22
	subf r9, r21, r22
	.endm

	//r9 <- 1 if 80000 <= r9 < 82000
	.macro IN_RANGE
	LI32 r3, 80000
	subf r9, r3, r9
	cmplwi r9, 2000
	li r9, 0
	bge 1f
	li r9, 1
1:
	.endm

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, AI
	LI32 r30, PI
	T_EXC_ARM 0x500
	li r9, 0
	stw r9, 4(r30)

	//stopped + reset : 0 , stays there
	li r9, AISFR
	stw r9, CR(r31)
	li r9, AISFR | SCRESET
	stw r9, CR(r31)
	lwz r9, SCNT(r31)
	CHECK 1, r9, 0
	LI32 r12, 100000
1:	addic. r12, r12, -1
	bne 1b
	lwz r9, SCNT(r31)
	CHECK 2, r9, 0
	//SCRESET reads 0
	lwz r9, CR(r31)
	andi. r9, r9, SCRESET
	CHECK 3, r9, 0

	//48 khz
	li r9, PSTAT | AISFR | SCRESET
	stw r9, CR(r31)
	MEASURE 96
	IN_RANGE
	CHECK 4, r9, 1
	//32 khz
	li r9, PSTAT | SCRESET
	stw r9, CR(r31)
	MEASURE 64
	IN_RANGE
	CHECK 5, r9, 1

	//AIIT match -> AIINT -> exception
	li r9, PI_AI
	stw r9, 4(r30)
	li r9, PSTAT | AISFR | AIINTMSK | AIINT
	stw r9, CR(r31)
	lwz r20, SCNT(r31)
	addi r20, r20, 20
	stw r20, IT(r31)
	T_EE_ON
	LI32 r12, 2000000
1:	T_EXC_COUNT r9, 0x500
	cmpwi r9, 0
	bne 2f
	addic. r12, r12, -1
	bne 1b
2:	T_EE_OFF
	lwz r21, SCNT(r31)
	T_EXC_COUNT r9, 0x500
	CHECK 6, r9, 1
	lwz r9, CR(r31)
	andi. r9, r9, AIINT
	CHECK 7, r9, AIINT
	//taken at the match , not before
	subf r9, r20, r21
	cmplwi r9, 4
	li r9, 0
	bgt 1f
	li r9, 1
1:	CHECK 8, r9, 1
	//ack : status and the pi cause drop
	li r9, PSTAT | AISFR | AIINTMSK | AIINT
	stw r9, CR(r31)
	lwz r9, CR(r31)
	andi. r9, r9, AIINT
	CHECK 9, r9, 0
	lwz r9, 0(r30)
	andi. r9, r9, PI_AI
	CHECK 10, r9, 0

	//AIINTVLD : the match is ignored
	li r9, PSTAT | AISFR | AIINTVLD
	stw r9, CR(r31)
	lwz r20, SCNT(r31)
	addi r20, r20, 5
	stw r20, IT(r31)
	addi r20, r20, 3
	WAIT_CNT
	lwz r9, CR(r31)
	andi. r9, r9, AIINT
	CHECK 11, r9, 0

	//unmasked match : status , no pi cause
	li r9, PSTAT | AISFR
	stw r9, CR(r31)
	lwz r20, SCNT(r31)
	addi r20, r20, 5
	stw r20, IT(r31)
	addi r20, r20, 3
	WAIT_CNT
	lwz r9, CR(r31)
	andi. r9, r9, AIINT
	CHECK 12, r9, AIINT
	lwz r9, 0(r30)
	andi. r9, r9, PI_AI
	CHECK 13, r9, 0

	//stop , ack
	li r9, AISFR | AIINT
	stw r9, CR(r31)
	li r9, 0
	stw r9, 4(r30)

	TEST_END
