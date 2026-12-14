//disc boot end to end : this dol is on a disc image (mkgcm.py) w/ the hw-tests apploader (apploader.S) ,
//nullGC boots the image (no dol argument) : the hle ipl puts the disc id , bi2 and fst in memory , the
//apploader loads this dol through the di , close returns its entry
//checks the os globals the boot leaves (public descriptions of the gamecube low memory : disc id at
//0x80000000 , boot magic 0x20 , memory size 0x28 , arena 0x30/0x34 , fst 0x38/0x3C , video mode 0xCC ,
//bi2 pointer 0xF4 , bus/cpu clocks 0xF8/0xFC) , the fst , a file read through the fst + di , the
//apploader's record of the calling convention , the di state after boot and the bats
//no oracle (gc hardware)
//real hardware notes : the console type (3) , the bi2 address (0x817FE000) and the arena values are
//nullGC's choices / ipl dependent (checks 8 , 9 , 12 , 13) ; a real ipl only runs licensed discs
//ngc-no-oracle
//ngc-gcm: --id NGCB01 --name boot_disc --region 1 --text hello.txt=nullGC_disc_file_0123456789
//ngc-expect-stdout: boot: disc NGCB01 , apploader 2026/01/01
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
#define PI 0xCC003000
#define INTSR 0x00
#define PI_DI 0x04
#define AP_MARK 0x80002F00

	TEST_BEGIN

	LI32 r31, DI
	LI32 r30, PI
	LI32 r29, 0x80000000

	//disc id , gcm magic
	lwz r9, 0(r29)
	CHECK 1, r9, 0x4E474342
	lwz r9, 4(r29)
	CHECK 2, r9, 0x30310000
	lwz r9, 0x1C(r29)
	CHECK 3, r9, 0xC2339F3D
	//boot magic , memory size , clocks , console type
	lwz r9, 0x20(r29)
	CHECK 4, r9, 0x0D15EA5E
	lwz r9, 0x28(r29)
	CHECK 5, r9, 0x01800000
	lwz r9, 0xF8(r29)
	CHECK 6, r9, 162000000
	lwz r9, 0xFC(r29)
	CHECK 7, r9, 486000000
	lwz r9, 0x2C(r29)
	CHECK 8, r9, 3
	//bi2 : region america -> ntsc
	lwz r28, 0xF4(r29)
	CHECK 9, r28, 0x817FE000
	lwz r9, 0x18(r28)
	CHECK 10, r9, 1
	lwz r9, 0xCC(r29)
	CHECK 11, r9, 0
	//arena : lo = 0 (the title's linker arena , sdk stacks sit above the bss) , hi = the fst
	lwz r9, 0x30(r29)
	CHECK 12, r9, 0
	lwz r27, 0x38(r29)
	lwz r9, 0x34(r29)
	CHECK_REG 13, r9, r27

	//fst : root dir w/ 2 entries , then hello.txt (27 bytes)
	lbz r9, 0(r27)
	CHECK 14, r9, 1
	lwz r9, 8(r27)
	CHECK 15, r9, 2
	lwz r9, 12(r27)
	CHECK 16, r9, 0
	lwz r9, 20(r27)
	CHECK 17, r9, 27
	//name table after the 2 entries
	lwz r9, 24(r27)
	CHECK 18, r9, 0x68656C6C
	lwz r9, 28(r27)
	CHECK 19, r9, 0x6F2E7478

	//the di after boot : cover closed , nothing pending , pi di line low
	lwz r9, CVR(r31)
	CHECK 20, r9, 0
	lwz r9, SR(r31)
	andi. r9, r9, 0x54
	CHECK 21, r9, 0
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_DI
	CHECK 22, r9, 0

	//read hello.txt through the fst entry
	LI32 r26, di_buf
	li r9, 0
	stw r9, 0(r26)
	stw r9, 24(r26)
	lis r3, 0xA800
	stw r3, CMD0(r31)
	lwz r3, 16(r27)
	srwi r3, r3, 2
	stw r3, CMD1(r31)
	li r3, 0x20
	stw r3, CMD2(r31)
	stw r26, MAR(r31)
	stw r3, LEN(r31)
	li r3, 3
	stw r3, CR(r31)
1:	lwz r3, CR(r31)
	andi. r3, r3, 1
	bne 1b
	lwz r9, SR(r31)
	CHECK 23, r9, 0x10
	li r9, 0x10
	stw r9, SR(r31)
	lwz r9, 0(r26)
	CHECK 24, r9, 0x6E756C6C
	lwz r9, 4(r26)
	CHECK 25, r9, 0x47435F64
	lwz r9, 24(r26)
	CHECK 26, r9, 0x37383900

	//the apploader's record : entry , init , main , close in that order , main ran once more than
	//it asked for reads (the final 0) , header + dol header + >= 1 section , close gave our entry
	LI32 r25, AP_MARK
	lwz r9, 0(r25)
	CHECK 27, r9, 0x41504C44
	lwz r9, 4(r25)
	CHECK 28, r9, 0x1234
	lwz r9, 8(r25)
	lwz r10, 0x10(r25)
	addi r10, r10, 1
	CHECK_REG 29, r9, r10
	lwz r9, 0x10(r25)
	li r10, 3
	cmplw r9, r10
	li r9, 1
	bge 2f
	li r9, 0
2:	CHECK 30, r9, 1
	lwz r9, 0x0C(r25)
	li r10, 0
	cmplw r9, r10
	li r9, 1
	bne 3f
	li r9, 0
3:	CHECK 31, r9, 1
	lwz r9, 0x14(r25)
	CHECK 32, r9, _start

	//bats the ipl leaves : 0x80000000 cached , 0xC0000000 uncached , 256 mb onto 0
	mfspr r9, 528
	CHECK 33, r9, 0x80001FFF
	mfspr r9, 536
	CHECK 34, r9, 0x80001FFF
	mfspr r9, 538
	CHECK 35, r9, 0xC0001FFF
	mfmsr r9
	andi. r9, r9, 0x30
	CHECK 36, r9, 0x30

	TEST_END

	.bss
	.balign 32
di_buf:
	.space 0x40
