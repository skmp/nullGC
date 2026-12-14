//supervisor / gekko only load-store behaviour : segment regs , tlb/dcbi , locked cache (dcbz_l , dma) ,
//wpar , stfs slicing , alignment/dsi/fp unavailable exceptions
//ngc-no-oracle	//supervisor ops , gekko locked cache , exceptions (qemu linux user mode has none of these)
//expected values come from the manuals , not an oracle :
// - stfs : pem appendix d.7 store algorithm , the fraction is sliced , no rounding , exp 874..896 denormalize by shifting
// - locked cache : gekko/750cl manual , hid2[lce] , dcbz_l allocates a zeroed line , dma_u/dma_l (len in lines ,
//   ld=1 ram -> cache , t is cleared once the command is queued , hid2[dmaql] counts queued commands)
//   the sdk maps 0xE0000000 w/ dbat3 , done here too (saved + restored)
// - alignment (0x600) : lmw/lwarx not word aligned , dcbz to a cache inhibited page (0xC... , the bat the loaders set)
//   dar = ea , dsisr 15-21 from the opcode (pem table) , 22-26 = rd , 27-31 (ra) only checked for lmw
// - dsi (0x300) : eciwx/ecowx w/ ear[e]=0 , dsisr[11] , + dsisr[6] for the store
// - fp unavailable (0x800) : lfd w/ msr[fp]=0
#include "test.h"

	//dcbz_l ra, rb (register numbers) , gas has no gekko mode
	.macro DCBZ_L ra, rb
	.long 0x100007EC | (\ra << 16) | (\rb << 11)
	.endm

	.data
	.balign 32
d_dbl:
	.long 0x3FF00000, 0x30000000	//1 + 2^-23 + 2^-24 , rounding would give 0x3F800002
	.long 0x36AC0000, 0x00000000	//1.75 * 2^-149
	.long 0xB6AC0000, 0x00000000	//-1.75 * 2^-149

	.bss
	.balign 32
b_buf:
	.space 64
b_dma:
	.space 64
b_dma2:
	.space 64

	TEST_BEGIN

	LI32 r20, b_buf
	li r29, 0

	//segment registers
	mfsr r22, 5
	LI32 r9, 0x12345678
	mtsr 5, r9
	mfsr r10, 5
	CHECK 1, r10, 0x12345678
	LI32 r13, 0x5ABCDEF0
	LI32 r9, 0x00FEDCBA
	mtsrin r9, r13
	mfsr r10, 5
	CHECK 2, r10, 0x00FEDCBA
	li r9, 0
	mtsr 5, r9
	mfsrin r10, r13
	CHECK 3, r10, 0
	mtsr 5, r22
	isync

	//tlb ops , dcbi of a clean line , no visible effect
	LI32 r9, 0x600DF00D
	stw r9, 0(r20)
	dcbf 0, r20
	sync
	dcbi 0, r20
	tlbie r20
	sync
	tlbsync
	sync
	lwz r10, 0(r20)
	CHECK 4, r10, 0x600DF00D

	//stfs slicing
	LI32 r21, d_dbl
	lfd f1, 0(r21)
	stfs f1, 8(r20)
	lwz r10, 8(r20)
	CHECK 5, r10, 0x3F800001
	lfd f2, 8(r21)
	stfs f2, 12(r20)
	lwz r10, 12(r20)
	CHECK 6, r10, 0x00000001
	lfd f3, 16(r21)
	stfs f3, 16(r20)
	lwz r10, 16(r20)
	CHECK 7, r10, 0x80000001

	//wpar address readback
	mfspr r22, 921
	LI32 r9, 0x0C008000
	mtspr 921, r9
	mfspr r10, 921
	rlwinm r10, r10, 0, 0, 26
	CHECK 8, r10, 0x0C008000
	mtspr 921, r22

	//locked cache , dbat3 -> 0xE0000000 128k , then lce , 16 lines allocated w/ dcbz_l
	mfspr r22, 920
	mfspr r30, 542
	mfspr r31, 543
	LI32 r9, 0xE0000002
	mtspr 543, r9
	LI32 r9, 0xE0000003
	mtspr 542, r9
	isync
	sync
	oris r9, r22, 0x1000
	mtspr 920, r9
	isync
	LI32 r23, 0xE0000000
	li r13, 0
1:	DCBZ_L 23, 13
	addi r13, r13, 32
	cmpwi r13, 512
	blt 1b

	lwz r10, 0x40(r23)
	CHECK 10, r10, 0
	LI32 r9, 0x0BADF00D
	stw r9, 0x10(r23)
	lwz r10, 0x10(r23)
	CHECK 11, r10, 0x0BADF00D
	lhz r10, 0x12(r23)
	CHECK 12, r10, 0xF00D
	lbz r10, 0x11(r23)
	CHECK 13, r10, 0xAD
	LI32 r9, 0x11111111
	stw r9, 0x20(r23)
	stw r9, 0x00(r23)
	//dcbz_l on an allocated line zeroes just it
	li r13, 4
	DCBZ_L 23, 13
	lwz r10, 0x00(r23)
	CHECK 14, r10, 0
	lwz r10, 0x10(r23)
	CHECK 15, r10, 0
	lwz r10, 0x20(r23)
	CHECK 16, r10, 0x11111111

	//dma ram -> lc , 2 lines to 0xE0000100
	LI32 r21, b_dma
	li r13, 0
	LI32 r9, 0x01020304
	LI32 r12, 0x04040404
2:	stwx r9, r21, r13
	add r9, r9, r12
	addi r13, r13, 4
	cmpwi r13, 64
	blt 2b
	dcbst 0, r21
	addi r9, r21, 32
	dcbst 0, r9
	sync
	rlwinm r9, r21, 0, 4, 31
	mtspr 922, r9
	LI32 r9, 0xE000011A	//ld , len_l 2 , t
	mtspr 923, r9
	bl dma_wait
	lwz r10, 0x100(r23)
	CHECK 17, r10, 0x01020304
	lwz r10, 0x13C(r23)
	CHECK 18, r10, 0x3D3E3F40
	lwz r10, 0x140(r23)
	CHECK 19, r10, 0

	//dma lc -> ram , 1 line from 0xE0000180
	LI32 r21, b_dma2
	li r9, -1
	li r13, 0
3:	stwx r9, r21, r13
	addi r13, r13, 4
	cmpwi r13, 64
	blt 3b
	dcbf 0, r21
	addi r9, r21, 32
	dcbf 0, r9
	sync
	LI32 r9, 0xCAFEBABE
	stw r9, 0x180(r23)
	LI32 r9, 0x55AA55AA
	stw r9, 0x18C(r23)
	rlwinm r9, r21, 0, 4, 31
	mtspr 922, r9
	LI32 r9, 0xE0000186	//store , len_l 1 , t
	mtspr 923, r9
	bl dma_wait
	lwz r10, 0(r21)
	CHECK 20, r10, 0xCAFEBABE
	lwz r10, 12(r21)
	CHECK 21, r10, 0x55AA55AA
	lwz r10, 16(r21)
	CHECK 22, r10, 0
	lwz r10, 32(r21)
	CHECK 23, r10, 0xFFFFFFFF
	mfspr r10, 923
	rlwinm r10, r10, 0, 30, 30
	CHECK 24, r10, 0

	//drop the locked lines , lce off , dbat3 back
	li r13, 0
4:	dcbi r23, r13
	addi r13, r13, 32
	cmpwi r13, 512
	blt 4b
	sync
	mtspr 920, r22
	isync
	mtspr 542, r30
	mtspr 543, r31
	isync

	//exceptions , handlers at 0x300 0x600 0x800 record vector r24 , dar r25 , dsisr r26 , srr0 r27 , srr1 r28 ,
	//count r29 and return past the faulting op w/ msr[fp] set
	li r3, 0x300
	bl install
	li r3, 0x600
	bl install
	li r3, 0x800
	bl install

	//lmw , not word aligned
	addi r21, r20, 2
	LI32 r30, 0x5A5A5A5A
	mr r31, r30
x_lmw:	lmw r30, 0(r21)
	CHECK 30, r29, 1
	CHECK 31, r24, 0x600
	LI32 r11, x_lmw
	CHECK_REG 32, r27, r11
	CHECK_REG 33, r25, r21
	CHECK 34, r26, 0x1FD5	//d form 46 : 0 0 111 , rd 30 , ra 21
	CHECK 35, r31, 0x5A5A5A5A

	//lwarx , not word aligned
x_lwarx:	lwarx r10, 0, r21
	CHECK 36, r29, 2
	CHECK 37, r24, 0x600
	LI32 r11, x_lwarx
	CHECK_REG 38, r27, r11
	CHECK_REG 39, r25, r21
	rlwinm r10, r26, 0, 0, 26
	CHECK 40, r10, 0x140	//xo 20 : 00 0 0000 , rd 10

	//dcbz , cache inhibited
	rlwinm r21, r20, 0, 7, 31
	oris r21, r21, 0xC000
x_dcbz:	dcbz 0, r21
	CHECK 41, r29, 3
	CHECK 42, r24, 0x600
	LI32 r11, x_dcbz
	CHECK_REG 43, r27, r11
	CHECK_REG 44, r25, r21
	rlwinm r10, r26, 0, 0, 26
	CHECK 45, r10, 0x17C00	//xo 1014 : 10 1 1111

	//eciwx/ecowx w/ ear[e]=0 , dsi
	mfspr r22, 282
	li r9, 0
	mtspr 282, r9
x_eciwx:	eciwx r10, 0, r20
	CHECK 46, r29, 4
	CHECK 47, r24, 0x300
	LI32 r11, x_eciwx
	CHECK_REG 48, r27, r11
	CHECK_REG 49, r25, r20
	CHECK 50, r26, 0x00100000
x_ecowx:	ecowx r10, 0, r20
	CHECK 51, r29, 5
	CHECK 52, r24, 0x300
	CHECK 53, r26, 0x02100000
	mtspr 282, r22

	//fp unavailable
	mfmsr r22
	rlwinm r9, r22, 0, 19, 17
	mtmsr r9
	isync
x_lfd:	lfd f4, 0(r20)
	CHECK 54, r29, 6
	CHECK 55, r24, 0x800
	LI32 r11, x_lfd
	CHECK_REG 56, r27, r11
	rlwinm r10, r28, 0, 18, 18
	CHECK 57, r10, 0
	mtmsr r22
	isync

	TEST_END

//dma_wait : t clear , then dmaql 0
dma_wait:
	mfspr r3, 923
	andi. r3, r3, 2
	bne dma_wait
1:	mfspr r3, 920
	rlwinm. r3, r3, 8, 28, 31
	bne 1b
	blr

//install : copy h_start..h_end to 0x80000000|r3 , patch the vector in , flush to the icache
install:
	oris r4, r3, 0x8000
	LI32 r5, h_start - 4
	li r6, (h_end - h_start) / 4
	mtctr r6
	addi r7, r4, -4
1:	lwzu r6, 4(r5)
	stwu r6, 4(r7)
	bdnz 1b
	lwz r6, 0(r4)
	or r6, r6, r3
	stw r6, 0(r4)
	li r5, 0
2:	dcbst r4, r5
	sync
	icbi r4, r5
	addi r5, r5, 32
	cmpwi r5, 96
	blt 2b
	sync
	isync
	blr

h_start:
	li r24, 0
	mfspr r25, 19
	mfspr r26, 18
	mfspr r27, 26
	mfspr r28, 27
	addi r29, r29, 1
	addi r3, r27, 4
	mtspr 26, r3
	ori r3, r28, 0x2000
	mtspr 27, r3
	rfi
h_end:
