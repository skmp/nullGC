//dvd interface reads w/ a disc in the drive (this dol , booted w/ its own disc image , mkgcm.py) :
//cover closed , disc id read (dma , mar/length after) , immediate read , reads of the dol back from the
//disc compared w/ memory , seek , transfer complete -> pi -> external exception , address out of range
//-> DEINT + request error sense , the sense clears once read , transfer time vs the time base
//no oracle (gc hardware) , expected values from public di / drive command descriptions (yagcd) ,
//gcm layout (disc magic 0xC2339F3D at 0x1C , main dol offset at 0x420) and scsi sense codes
//(key 5 asc 0x21 : address out of range)
//real hardware notes : needs a disc loader that keeps the drive usable (the image burnt / emulated) ;
//the timing window (check 30) is wide , a real drive's seek varies
//ngc-no-oracle
//ngc-gcm: --id NGCR01 --name di_read
//ngc-gcm-with-dol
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
#define DISC_MAGIC 0xC2339F3D

	T_EXC_STUB 0x500

	//start a read : r3 = disc offset , r4 = length , r5 = dst , r6 = DICR (3 dma , 1 immediate)
	//clobbers r3 r7
	.macro DI_READ
	lis r7, 0xA800
	stw r7, CMD0(r31)
	srwi r3, r3, 2
	stw r3, CMD1(r31)
	stw r4, CMD2(r31)
	stw r5, MAR(r31)
	stw r4, LEN(r31)
	stw r6, CR(r31)
	.endm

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
	li r3, 0x54
	stw r3, SR(r31)

	//disc in : cover closed
	lwz r9, CVR(r31)
	andi. r9, r9, 1
	CHECK 1, r9, 0
	//the boot left the disc id in low memory
	LI32 r10, 0x80000000
	lwz r9, 0(r10)
	CHECK 2, r9, 0x4E474352
	lwz r9, 0x1C(r10)
	CHECK 3, r9, DISC_MAGIC

	//disc id read : cmd 0xA8 sub 0x40 , 0x20 bytes
	li r9, 0
	stw r9, 0(r28)
	stw r9, 0x1C(r28)
	LI32 r3, 0xA8000040
	stw r3, CMD0(r31)
	li r3, 0
	stw r3, CMD1(r31)
	li r3, 0x20
	stw r3, CMD2(r31)
	stw r28, MAR(r31)
	stw r3, LEN(r31)
	li r3, 3
	stw r3, CR(r31)
	lwz r9, CR(r31)
	CHECK 4, r9, 3
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 5, r9, 0x10
	lwz r9, 0(r28)
	CHECK 6, r9, 0x4E474352
	lwz r9, 4(r28)
	CHECK 7, r9, 0x30310000
	lwz r9, 0x1C(r28)
	CHECK 8, r9, DISC_MAGIC
	lwz r9, LEN(r31)
	CHECK 9, r9, 0
	lwz r9, MAR(r31)
	addi r10, r28, 0x20
	clrlwi r10, r10, 6
	CHECK_REG 10, r9, r10
	li r9, 0x10
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 11, r9, 0

	//immediate read : 4 bytes into DIIMMBUF
	li r3, 0x1C
	li r4, 4
	mr r5, r28
	li r6, 1
	DI_READ
	DI_WAIT
	lwz r9, IMM(r31)
	CHECK 12, r9, DISC_MAGIC
	li r9, 0x10
	stw r9, SR(r31)

	//the dol offset (header 0x420) , its header , then the first 0x40 bytes of text0 , compared w/ memory
	li r3, 0x420
	li r4, 0x20
	mr r5, r28
	li r6, 3
	DI_READ
	DI_WAIT
	lwz r27, 0(r28)
	mr r9, r27
	andi. r9, r9, 0xFF
	CHECK 13, r9, 0
	mr r3, r27
	li r4, 0x100
	LI32 r5, di_dol
	li r6, 3
	DI_READ
	DI_WAIT
	LI32 r26, di_dol
	lwz r9, 0x48(r26)
	CHECK 14, r9, 0x80003100
	lwz r9, 0xE0(r26)
	CHECK 15, r9, 0x80003100
	lwz r3, 0(r26)
	add r3, r3, r27
	li r4, 0x40
	mr r5, r28
	li r6, 3
	DI_READ
	DI_WAIT
	LI32 r10, 0x80003100
	lwz r9, 0(r28)
	lwz r11, 0(r10)
	CHECK_REG 16, r9, r11
	lwz r9, 0x3C(r28)
	lwz r11, 0x3C(r10)
	CHECK_REG 17, r9, r11
	li r9, 0x10
	stw r9, SR(r31)

	//seek : transfer complete , nothing moves
	lis r3, 0xAB00
	stw r3, CMD0(r31)
	li r3, 0x8000 >> 2
	stw r3, CMD1(r31)
	li r3, 1
	stw r3, CR(r31)
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 18, r9, 0x10

	//TCINT w/ its mask -> pi -> exception
	li r9, 0x18
	stw r9, SR(r31)
	li r9, PI_DI
	stw r9, INTMR(r30)
	li r3, 0
	li r4, 0x20
	mr r5, r28
	li r6, 3
	DI_READ
	T_EE_ON
	//spin until the exception was taken
	LI32 r10, T_EXC_SLOT(0x500)
2:	lwz r9, T_X_COUNT(r10)
	cmpwi r9, 0
	beq 2b
	CHECK 19, r9, 1
	lwz r9, CR(r31)
	CHECK 20, r9, 2
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_DI
	CHECK 21, r9, PI_DI
	li r9, 0x18
	stw r9, SR(r31)
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_DI
	CHECK 22, r9, 0
	li r9, 0
	stw r9, SR(r31)
	stw r9, INTMR(r30)

	//past the end of a disc : DEINT , request error gives the sense , then it is cleared
	lis r3, 0x6000
	li r4, 0x20
	mr r5, r28
	li r6, 3
	DI_READ
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 23, r9, 0x04
	lis r3, 0xE000
	stw r3, CMD0(r31)
	li r3, 1
	stw r3, CR(r31)
	DI_WAIT
	lwz r9, IMM(r31)
	CHECK 24, r9, 0x00052100
	li r3, 1
	stw r3, CR(r31)
	DI_WAIT
	lwz r9, IMM(r31)
	CHECK 25, r9, 0
	li r9, 0x14
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 26, r9, 0

	//inside the disc past the end of the image : 0s (a gcm is 1.4 gb , test images are trimmed)
	li r9, -1
	stw r9, 0(r28)
	lis r3, 0x1000
	li r4, 0x20
	mr r5, r28
	li r6, 3
	DI_READ
	DI_WAIT
	lwz r9, SR(r31)
	CHECK 27, r9, 0x10
	lwz r9, 0(r28)
	CHECK 28, r9, 0
	li r9, 0x10
	stw r9, SR(r31)

	//64 kb streamed on from there : a 2-3 mb/s drive needs >= 16 ms (648000 tb ticks at 40.5 mhz) ,
	//well under 200 ms
	mftb r25
	lis r3, 0x1000
	addi r3, r3, 0x20
	lis r4, 1
	LI32 r5, di_big
	li r6, 3
	DI_READ
	DI_WAIT
	mftb r24
	subf r24, r25, r24
	LI32 r9, 648000
	cmplw r24, r9
	li r9, 0
	blt 3f
	LI32 r9, 8100000
	cmplw r24, r9
	li r9, 1
	blt 3f
	li r9, 2
3:	CHECK 29, r9, 1
	lwz r9, SR(r31)
	CHECK 30, r9, 0x10
	li r9, 0x10
	stw r9, SR(r31)

	TEST_END

	.bss
	.balign 32
di_buf:
	.space 0x40
di_dol:
	.space 0x100
di_big:
	.space 0x10000
