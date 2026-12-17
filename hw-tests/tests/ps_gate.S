//paired single gating: hid2[pse]/hid2[lsqe] -> program exception (illegal), msr[fp]=0 -> fp unavailable
//ngc-no-oracle
//from the gekko manual: pse=0 makes every ps_* and psq_* illegal, lsqe=0 makes the non indexed
//psq_l/lu/st/stu illegal (psq_lx.. still work), and they are fp ops for msr[fp]
//handlers at 0x700/0x800 record srr0/srr1/vector in r25/r26/r27 and return past the instruction
#include "test.h"
	.machine "750cl"

	.macro CHECK_EXC id, vec, lbl
	CHECK \id, r27, \vec
	LI32 r10, \lbl
	CHECK_REG \id+1, r25, r10
	li r27, 0
	.endm

	//the bits are sampled when a line gets into the icache (wii) , drop what follows so it is fetched again
	.macro HID2_WR
	mtspr 920, r3
	sync
	isync
	LI32 r3, 7f
	li r4, 16
	mtctr r4
7:	icbi 0, r3
	addi r3, r3, 32
	bdnz 7b
	sync
	isync
	.endm

	.macro HID2_SET bits
	mfspr r3, 920
	oris r3, r3, \bits
	HID2_WR
	.endm

	.macro HID2_CLR bits
	LI32 r4, ~(\bits << 16)
	mfspr r3, 920
	and r3, r3, r4
	HID2_WR
	.endm

	.macro MSR_FP on
	mfmsr r3
	.if \on
	ori r3, r3, 0x2000
	.else
	rlwinm r3, r3, 0, 19, 17
	.endif
	mtmsr r3
	isync
	.endm

	.data
	.balign 32
d_pair:
	.long 0x3F800000, 0x40000000

	.bss
	.balign 32
b_buf:
	.space 32

	.text
	//copied to the vectors, runs w/ ir/dr off
exc_700:
	mfspr r25, 26
	mfspr r26, 27
	li r27, 0x700
	addi r28, r25, 4
	mtspr 26, r28
	rfi
exc_800:
	mfspr r25, 26
	mfspr r26, 27
	li r27, 0x800
	addi r28, r25, 4
	mtspr 26, r28
	rfi
exc_end:

//copy [r3,r4) to r5, then flush d / invalidate i for the line
copy_vec:
	lwz r6, 0(r3)
	stw r6, 0(r5)
	dcbst 0, r5
	sync
	icbi 0, r5
	addi r3, r3, 4
	addi r5, r5, 4
	cmpw r3, r4
	blt copy_vec
	isync
	blr

	TEST_BEGIN

	LI32 r3, exc_700
	LI32 r4, exc_800
	LI32 r5, 0x80000700
	bl copy_vec
	LI32 r3, exc_800
	LI32 r4, exc_end
	LI32 r5, 0x80000800
	bl copy_vec

	HID2_SET 0xA000
	MSR_FP 1
	li r3, 0
	mtspr 912, r3
	LI32 r20, d_pair
	LI32 r21, b_buf
	li r27, 0
	li r22, 0

	//enabled: no exception
	psq_l f1, 0(r20), 0, 0
	ps_add f2, f1, f1
	CHECK 1, r27, 0

	//pse=0 : ps_* , psq_lx and psq_l are illegal
	HID2_CLR 0x2000
g_add:
	ps_add f2, f1, f1
	CHECK_EXC 2, 0x700, g_add
	rlwinm r10, r26, 0, 12, 12
	CHECK 4, r10, 0x00080000
g_lx:
	psq_lx f2, r20, r22, 0, 0
	CHECK_EXC 5, 0x700, g_lx
g_l:
	psq_l f2, 0(r20), 0, 0
	CHECK_EXC 7, 0x700, g_l
	HID2_SET 0x2000

	//lsqe=0 : psq_l/psq_st illegal , psq_lx/psq_stx fine
	HID2_CLR 0x8000
g_l2:
	psq_l f2, 0(r20), 0, 0
	CHECK_EXC 9, 0x700, g_l2
g_st:
	psq_st f1, 0(r21), 0, 0
	CHECK_EXC 11, 0x700, g_st
	psq_stx f1, r21, r22, 0, 0
	CHECK 13, r27, 0
	lwz r10, 4(r21)
	CHECK 14, r10, 0x40000000
	HID2_SET 0x8000

	//msr[fp]=0 : fp unavailable , srr1 has fp clear
	MSR_FP 0
g_fadd:
	ps_add f2, f1, f1
	CHECK_EXC 15, 0x800, g_fadd
	rlwinm r10, r26, 0, 18, 18
	CHECK 17, r10, 0
g_fst:
	psq_st f1, 0(r21), 0, 0
	CHECK_EXC 18, 0x800, g_fst
g_flx:
	psq_lx f2, r20, r22, 0, 0
	CHECK_EXC 20, 0x800, g_flx
	MSR_FP 1
	ps_add f2, f1, f1
	CHECK 22, r27, 0

	TEST_END
