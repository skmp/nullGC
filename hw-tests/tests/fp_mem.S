//fp / ps loads and stores : the alignment exceptions , and the conversions on captured vectors
//ngc-no-oracle
//all measured on a wii , not confirmed on a gamecube (docs/hw/FPU.md) :
//every fp load / store off a word takes an alignment exception , the doubles on a word don't . dsisr as in the pem ,
//the psq ones give rt and ra only . rA and the target stay . the quantized int types go anywhere
//fp_mem.inc : psq_st , stfs and psq_l of corner values , ids 1000 + record * 8 + 1.. , see the V macro
#include "test.h"
	.machine "750cl"

	//lanes loaded as singles (psq_l) or doubles , gqr1 , the two doubles or the two singles and 0 0
	.macro V z, gqr, a, b, c, d
	.long \z, \gqr, 0, 0, \a, \b, \c, \d
	.set v_n, v_n + 1
	.endm
	//psq_st of them w/ the gqr's store type (two words) , stfs , 0 , psq_l of the first 8 bytes as ps0 ps1 doubles
	.macro E a, b, c, e, f, g, h
	.long \a, \b, \c, 0, \e, \f, \g, \h
	.endm

	.set v_n, 0
	.data
	.balign 32
v_tab:
#include "tests/fp_mem.inc"
d_vals:
	.long 0x3FF80000, 0x00000000
	.long 0x00010203, 0x04050607

	.bss
	.balign 32
v_out:
	.space v_n * 32
b_buf:
	.space 64

	.text
	//copied to 0x600 , counts in r27 , dar/dsisr in r25/r26 , returns behind the op
exc_600:
	mtspr 272, r3
	mfsrr0 r3
	addi r3, r3, 4
	mtsrr0 r3
	mfdar r25
	mfdsisr r26
	addi r27, r27, 1
	mfspr r3, 272
	rfi
exc_end:

	//op w/ ra = r12 rb = r13 , ea = b_buf + 2 + off (r13 = 4)
	.macro ALN id, dsisr, off, op:vararg
	addi r12, r21, 2
	li r27, 0
	\op
	CHECK \id, r27, 1
	CHECK \id+1, r26, \dsisr
	addi r10, r21, 2 + \off
	CHECK_REG \id+2, r25, r10
	addi r10, r21, 2
	CHECK_REG \id+3, r12, r10
	.endm
	.macro ALN_OK id, op:vararg
	addi r12, r21, 4
	li r27, 0
	\op
	CHECK \id, r27, 0
	.endm

	TEST_BEGIN

	mfspr r3, 920
	oris r3, r3, 0xA000
	mtspr 920, r3
	li r3, 0
	mtspr 912, r3
	isync
	LI32 r3, exc_600
	LI32 r4, exc_end
	LI32 r5, 0x80000600
1:	lwz r6, 0(r3)
	stw r6, 0(r5)
	dcbst 0, r5
	sync
	icbi 0, r5
	addi r3, r3, 4
	addi r5, r5, 4
	cmpw r3, r4
	blt 1b
	sync
	isync

	LI32 r21, b_buf
	LI32 r20, d_vals
	li r13, 4
	lfd f0, 0(r21)
	mtfsf 0xFF, f0
	lfd f1, 0(r20)

	ALN 1, 0x0000202C, 0, lfs f1, 0(r12)
	ALN 5, 0x0000602C, 0, lfsu f1, 0(r12)
	ALN 9, 0x0000242C, 0, lfd f1, 0(r12)
	ALN 13, 0x0000642C, 0, lfdu f1, 0(r12)
	ALN 17, 0x0000282C, 0, stfs f1, 0(r12)
	ALN 21, 0x0000682C, 0, stfsu f1, 0(r12)
	ALN 25, 0x00002C2C, 0, stfd f1, 0(r12)
	ALN 29, 0x00006C2C, 0, stfdu f1, 0(r12)
	ALN 33, 0x0001A02C, 4, lfsx f1, r12, r13
	ALN 37, 0x0001E02C, 4, lfsux f1, r12, r13
	ALN 41, 0x0001A42C, 4, lfdx f1, r12, r13
	ALN 45, 0x0001E42C, 4, lfdux f1, r12, r13
	ALN 49, 0x0001A82C, 4, stfsx f1, r12, r13
	ALN 53, 0x0001E82C, 4, stfsux f1, r12, r13
	ALN 57, 0x0001AC2C, 4, stfdx f1, r12, r13
	ALN 61, 0x0001EC2C, 4, stfdux f1, r12, r13
	ALN 65, 0x0001BC2C, 4, stfiwx f1, r12, r13
	ALN 69, 0x0000002C, 0, psq_l f1, 0(r12), 0, 0
	ALN 73, 0x0000002C, 0, psq_lu f1, 0(r12), 0, 0
	ALN 77, 0x0000002C, 0, psq_st f1, 0(r12), 0, 0
	ALN 81, 0x0000002C, 0, psq_stu f1, 0(r12), 0, 0
	ALN 85, 0x0000002C, 4, psq_lx f1, r12, r13, 0, 0
	ALN 89, 0x0000002C, 4, psq_lux f1, r12, r13, 0, 0
	ALN 93, 0x0000002C, 4, psq_stx f1, r12, r13, 0, 0
	ALN 97, 0x0000002C, 4, psq_stux f1, r12, r13, 0, 0
	ALN 101, 0x0000002C, 0, psq_l f1, 0(r12), 1, 0
	//nothing loaded , nothing stored
	stfd f1, 32(r21)
	lwz r9, 32(r21)
	CHECK 110, r9, 0x3FF80000
	lwz r9, 0(r21)
	CHECK 111, r9, 0
	lwz r9, 4(r21)
	CHECK 112, r9, 0

	//doubles on an odd word
	ALN_OK 113, stfd f1, 0(r12)
	ALN_OK 114, lfd f2, 0(r12)
	stfd f2, 32(r21)
	lwz r9, 32(r21)
	CHECK 115, r9, 0x3FF80000
	//u16 from an odd byte
	LI32 r9, 0x00050005
	mtspr 913, r9
	addi r12, r20, 1 + 8
	li r27, 0
	psq_l f3, 0(r12), 0, 1
	CHECK 116, r27, 0
	psq_st f3, 32(r21), 0, 0
	lwz r9, 32(r21)
	CHECK 117, r9, 0x43810000	//0x0102
	lwz r9, 36(r21)
	CHECK 118, r9, 0x44410000	//0x0304

	//the vectors
	LI32 r20, v_tab
	LI32 r21, v_out
	LI32 r22, b_buf
	li r23, 1000
v_loop:
	lwz r9, 4(r20)
	mtspr 913, r9
	isync
	lwz r9, 0(r20)
	cmpwi r9, 0
	bne 2f
	lfd f6, 16(r20)
	lfd f7, 24(r20)
	ps_merge00 f1, f6, f7
	lfd f1, 16(r20)
	b 3f
2:	psq_l f1, 16(r20), 0, 0
3:	li r9, 0
	stw r9, 0(r21)
	stw r9, 4(r21)
	stw r9, 12(r21)
	psq_st f1, 0(r21), 0, 1
	stfs f1, 8(r21)
	psq_l f2, 16(r20), 0, 1
	stfd f2, 16(r21)
	ps_merge11 f2, f2, f2
	stfd f2, 24(r21)
	.irp o, 0, 4, 8, 12, 16, 20, 24, 28
	lwz r3, \o(r21)
	lwz r4, 32 + \o(r20)
	addi r5, r23, 1 + \o / 4
	bl t_check
	.endr
	addi r20, r20, 64
	addi r21, r21, 32
	addi r23, r23, 8
	LI32 r9, 1000 + v_n * 8
	cmpw r23, r9
	blt v_loop
	.set t_count, t_count + v_n * 8

	TEST_END
