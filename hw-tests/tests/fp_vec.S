//every fp / ps arithmetic op on captured vectors , one record each : the operands (both lanes , single or double
//loaded) , the fpscr before , and what a wii gave : ps0 , ps1 , both as psq_st sees them , fpscr , cr
//ngc-no-oracle
//fp_vec.inc : inputs from a generator biased to the corners (denormals , halfway cases , cancellations , nans , all
//rounding modes , ni , enables) , the picks favour what nullGC had wrong before the capture . docs/hw/FPU.md has the
//rules behind them . broadway values , not confirmed on a gamecube
//check ids : record * 8 + 1.. : ps0 hi lo , ps1 hi lo , psq_st w0 w1 , fpscr , cr . v_out keeps all the results
#include "test.h"
	.machine "750cl"

	//op index , single loaded registers (bit 0 f2 , 1 f3 , 2 f4 , 3 f1) , fpscr
	.macro V op, z, fs
	.long \op, \z, 0, \fs
	.set v_n, v_n + 1
	.endm
	//a register : ps0 , ps1 as doubles , or the two singles and 0 0
	.macro R a, b, c, d
	.long \a, \b, \c, \d
	.endm
	//the result
	.macro E a, b, c, d, e, f, g, h
	.long \a, \b, \c, \d, \e, \f, \g, \h
	.endm

	.set v_n, 0
	.data
	.balign 32
v_tab:
#include "tests/fp_vec.inc"

	.bss
	.balign 32
v_out:
	.space v_n * 32
b_tmp:
	.space 32

	TEST_BEGIN

	mfspr r3, 920
	oris r3, r3, 0xA000
	mtspr 920, r3
	li r3, 0
	mtspr 912, r3
	isync
	LI32 r20, v_tab
	LI32 r21, v_out
	LI32 r22, b_tmp
	lfd f0, 0(r22)
	li r23, 0

v_loop:
	mtfsf 0xFF, f0
	lwz r9, 4(r20)
	.irp n, 1, 2, 3, 4
	.set k, (\n + 2) & 3
	andi. r0, r9, 1 << k
	bne 2f
	lfd f6, 16 + k * 16(r20)
	lfd f7, 24 + k * 16(r20)
	ps_merge00 \n, f6, f7
	lfd \n, 16 + k * 16(r20)
	b 3f
2:	psq_l \n, 16 + k * 16(r20), 0, 0
3:
	.endr
	lwz r9, 0(r20)
	slwi r9, r9, 3
	LI32 r10, v_ops
	add r9, r9, r10
	mtctr r9
	lfd f10, 8(r20)
	li r0, 0
	mtcr r0
	mtfsf 0xFF, f10
	bctrl
	mffs f8
	mtfsf 0xFF, f0
	mfcr r0
	stfd f1, 0(r21)
	ps_merge11 f9, f1, f1
	stfd f9, 8(r21)
	psq_st f1, 16(r21), 0, 0
	stfd f8, 0(r22)
	lwz r9, 4(r22)
	stw r9, 24(r21)
	stw r0, 28(r21)
	.irp o, 0, 4, 8, 12, 16, 20, 24, 28
	lwz r3, \o(r21)
	lwz r4, 80 + \o(r20)
	addi r5, r23, 1 + \o / 4
	bl t_check
	.endr
	addi r20, r20, 112
	addi r21, r21, 32
	addi r23, r23, 8
	LI32 r9, v_n * 8
	cmpw r23, r9
	blt v_loop
	.set t_count, v_n * 8

	TEST_END

	.balign 32
v_ops:
	V_OPS
