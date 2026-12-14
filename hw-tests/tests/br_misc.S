//branch odds and ends , mcrxr , xer/lr/ctr through mtspr/mfspr , mftb (user level only)
//expected values from the ppc programming environments manual , qemu-ppc -cpu 750 agrees
#include "test.h"

	TEST_BEGIN

	//b/bl long forward and backward
	li r10, 0
	b 2f
1:	addi r10, r10, 1
	b 3f
2:	addi r10, r10, 2
	b 1b
3:	CHECK 1, r10, 3
	bl 5f
4:	b 6f
5:	mflr r10
	LI32 r11, 4b
	CHECK_REG 2, r10, r11
	b 4b
6:
	//blr / bctr ignore the low 2 bits of the target
	LI32 r0, 7f+3
	mtlr r0
	li r10, 0
	blr
	li r10, 1
7:	CHECK 3, r10, 0
	LI32 r0, 8f+2
	mtctr r0
	li r10, 0
	bctr
	li r10, 1
8:	CHECK 4, r10, 0
	mfctr r10
	LI32 r11, 8b+2
	CHECK_REG 5, r10, r11

	//bctrl , lr = next , target = ctr
	LI32 r0, 9f
	mtctr r0
	bctrl
10:	b 11f
9:	mflr r10
	LI32 r11, 10b
	CHECK_REG 6, r10, r11
11:
	//bdnz w/ ctr 0 runs 2^32 times , just check the wrap
	li r0, 0
	mtctr r0
	bdz 12f
12:	mfctr r10
	CHECK 7, r10, 0xFFFFFFFF

	//bdnzt/bdzf on another cr field
	li r0, 2
	mtctr r0
	crset 4*cr6+gt
	li r10, 0
	bdzt 4*cr6+gt, 13f
	li r10, 1
13:	CHECK 8, r10, 1
	bdzt 4*cr6+gt, 14f
	li r10, 2
14:	CHECK 9, r10, 1

	//mcrxr : cr field <- xer so ov ca 0 , xer[0-3] cleared , byte count kept
	LI32 r0, 0xE000007F
	mtxer r0
	mcrxr cr3
	mfcr r10
	rlwinm r10, r10, 16, 28, 31
	CHECK 10, r10, 0xE
	mfxer r10
	CHECK 11, r10, 0x7F
	LI32 r0, 0xA0000005
	mtxer r0
	mcrxr cr0
	mfcr r10
	rlwinm r10, r10, 4, 28, 31
	CHECK 12, r10, 0xA
	mfxer r10
	CHECK 13, r10, 5
	li r0, 0
	mtxer r0
	mcrxr cr7
	mfcr r10
	rlwinm r10, r10, 0, 28, 31
	CHECK 14, r10, 0
	LI32 r0, 0x40000000
	mtxer r0
	mcrxr cr7
	mfcr r10
	rlwinm r10, r10, 0, 28, 31
	CHECK 15, r10, 4

	//xer fields round trip
	LI32 r0, 0xE000007F
	mtspr 1, r0
	mfspr r10, 1
	CHECK 16, r10, 0xE000007F
	LI32 r0, 0x20000010
	mtxer r0
	mfxer r10
	CHECK 17, r10, 0x20000010
	CLR_XER

	//lr/ctr through the generic spr numbers
	LI32 r0, 0x12345678
	mtspr 8, r0
	mflr r10
	CHECK 18, r10, 0x12345678
	LI32 r0, 0x9ABCDEF0
	mtspr 9, r0
	mfctr r10
	CHECK 19, r10, 0x9ABCDEF0
	mfspr r10, 9
	CHECK 20, r10, 0x9ABCDEF0

	//mfcr after mtcrf of single fields
	li r0, 0
	mtcrf 0xFF, r0
	LI32 r0, 0x89ABCDEF
	mtcrf 0x10, r0
	mfcr r10
	CHECK 21, r10, 0x000B0000
	crclr eq	//CHECK set cr0 eq
	mtcrf 0x01, r0
	mfcr r10
	CHECK 22, r10, 0x000B000F

	//time base counts up , tbu:tbl stays consistent
	mftb r10
	li r0, 200
	mtctr r0
15:	bdnz 15b
	mftb r11
	subf r12, r10, r11
	//at least 1 tick , less than 2^24 (any sane timer)
	addi r12, r12, -1
	lis r13, 0x100
	li r14, 0
	cmplw r12, r13
	bge 16f
	li r14, 1
16:	CHECK 23, r14, 1
	//tbu read twice is equal or one more
	mftbu r10
	mftbu r11
	subf r12, r10, r11
	li r14, 0
	cmplwi r12, 1
	bgt 17f
	li r14, 1
17:	CHECK 24, r14, 1

	TEST_END
