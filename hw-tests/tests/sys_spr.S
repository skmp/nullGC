//supervisor sprs : storage round trips , pvr , hid0/hid2 , gqr , wpar , dma , bats , tb/dec writes
//no oracle (supervisor) , expected values from the 750cl / gekko user manuals (spr descriptions) ;
//only defined fields are written (reserved bits may read 0 on hw) and everything is restored
//ngc-no-oracle
#include "test.h"

	.macro RT id, n, val
	LI32 r9, \val
	mtspr \n, r9
	mfspr r10, \n
	CHECK \id, r10, \val
	.endm

	TEST_BEGIN

	//ee off
	mfmsr r31
	rlwinm r31, r31, 0, 17, 15
	mtmsr r31
	isync

	//sprg0-3 , srr0/1 , dar , dsisr
	RT 1, 272, 0x11223344
	RT 2, 273, 0x55667788
	RT 3, 274, 0x99AABBCC
	RT 4, 275, 0xDDEEFF00
	RT 5, 26, 0x80001234
	RT 6, 27, 0x0000B032
	RT 7, 19, 0x8123456C
	RT 8, 18, 0x42000000

	//pvr : gekko is version 0x0008 (the revision field varies)
	mfpvr r10
	srwi r10, r10, 16
	CHECK 9, r10, 0x0008

	//hid0 written back as read
	mfspr r20, 1008
	mtspr 1008, r20
	mfspr r10, 1008
	CHECK_REG 10, r10, r20

	//hid2 : lsqe/wpe/pse r/w , dmaql (4-7) read only , 0 w/ no dma queued
	mfspr r20, 920
	rlwinm r9, r20, 0, 3, 31
	oris r9, r9, 0xA000
	oris r9, r9, 0x0F00
	mtspr 920, r9
	mfspr r10, 920
	rlwinm r11, r10, 0, 0, 2
	CHECK 11, r11, 0xA0000000
	rlwinm r11, r10, 0, 4, 7
	CHECK 12, r11, 0
	rlwinm r9, r20, 0, 3, 31
	oris r9, r9, 0x4000
	mtspr 920, r9
	mfspr r10, 920
	rlwinm r11, r10, 0, 0, 2
	CHECK 13, r11, 0x40000000
	mtspr 920, r20

	//gqr0-7 , defined fields only (ld scale/type , st scale/type)
	mfspr r20, 912
	mfspr r21, 913
	mfspr r22, 914
	mfspr r23, 915
	mfspr r24, 916
	mfspr r25, 917
	mfspr r26, 918
	mfspr r27, 919
	RT 14, 912, 0x01043F04
	RT 15, 913, 0x02053E05
	RT 16, 914, 0x03063D06
	RT 17, 915, 0x04073C07
	RT 18, 916, 0x3F000100
	RT 19, 917, 0x20072007
	RT 20, 918, 0x00000000
	RT 21, 919, 0x3F073F07
	mtspr 912, r20
	mtspr 913, r21
	mtspr 914, r22
	mtspr 915, r23
	mtspr 916, r24
	mtspr 917, r25
	mtspr 918, r26
	mtspr 919, r27

	//wpar : gather pipe address , bne (bit 31) is 0 w/ nothing written to the pipe
	mfspr r20, 921
	RT 22, 921, 0x0C008000
	mtspr 921, r20

	//dma_u , dma_l w/o the trigger
	mfspr r20, 922
	mfspr r21, 923
	RT 23, 922, 0x00400002
	RT 24, 923, 0xE0000010
	mtspr 922, r20
	mtspr 923, r21

	//bat3 pairs w/ vs=vp=0 (unused while invalid) , restored
	mfspr r20, 542
	mfspr r21, 543
	RT 25, 543, 0x0C00002A
	RT 26, 542, 0xC0001FFC
	mtspr 542, r20
	mtspr 543, r21
	isync
	mfspr r20, 534
	mfspr r21, 535
	RT 27, 535, 0x0C00002A
	RT 28, 534, 0xC0001FFC
	isync
	mtspr 534, r20
	mtspr 535, r21
	isync

	//user perf monitor views read the supervisor ones
	mfspr r10, 952
	mfspr r11, 936
	CHECK_REG 29, r11, r10

	//time base writes : tbl then tbu then tbl
	li r0, 0
	mttbl r0
	LI32 r0, 0x12345678
	mttbu r0
	li r0, 0x100
	mttbl r0
	mftbu r10
	mftb r11
	CHECK 30, r10, 0x12345678
	addi r11, r11, -0x100
	li r12, 0
	cmplwi r11, 0x1000
	bge 1f
	li r12, 1
1:	CHECK 31, r12, 1

	//tbl carries into tbu
	li r0, 0
	mttbl r0
	li r0, 5
	mttbu r0
	LI32 r0, 0xFFFFFF00
	mttbl r0
	LI32 r0, 1000000
	mtctr r0
2:	mftbu r10
	cmpwi r10, 5
	bne 3f
	bdnz 2b
3:	CHECK 32, r10, 6
	mftb r11
	li r12, 0
	cmplwi r11, 0x1000
	bge 4f
	li r12, 1
4:	CHECK 33, r12, 1

	//dec write / read back
	LI32 r0, 0x7FFFFFFF
	mtdec r0
	mfdec r10
	subf r10, r10, r0
	li r12, 0
	cmplwi r10, 0x1000
	bge 5f
	li r12, 1
5:	CHECK 34, r12, 1

	//tb and dec tick at the same rate (both bus/4)
	mftb r10
	mfdec r11
	li r0, 2000
	mtctr r0
6:	bdnz 6b
	mftb r12
	mfdec r13
	subf r14, r10, r12
	subf r15, r13, r11
	subf r14, r15, r14
	addi r14, r14, 1
	li r12, 0
	cmplwi r14, 2
	bgt 7f
	li r12, 1
7:	CHECK 35, r12, 1
	//and it moved
	li r12, 0
	cmplwi r15, 10
	blt 8f
	li r12, 1
8:	CHECK 36, r12, 1

	TEST_END
