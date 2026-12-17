//freestanding gc entry, linked first at 0x80003100 (nullGC boots there)
#include "test.h"

	.section .init, "ax"
	.globl _start
_start:
#ifdef NGC_HW_WII
	//called by the wii monitor (wii/mon.c) , t_finish goes back to it
	mflr r3
	lis r4, wii_lr@ha
	stw r3, wii_lr@l(r4)
#endif
	//clear bss, the stack lives at its end
	LI32 r3, __bss_start
	LI32 r4, __bss_end
	bl t_clear
	LI32 r1, _stack_top
	li r0, 0
	stwu r0, -16(r1)
	//clear the result block, magic goes in last
	LI32 r3, t_result
	LI32 r4, t_result + T_R_SIZE
	bl t_clear
	b test_body

//zero [r3,r4), word aligned
t_clear:
	li r0, 0
1:	cmpw r3, r4		//cmpl is not in the interpreter yet, all of mem1 has the same sign
	bge 2f
	stw r0, 0(r3)
	addi r3, r3, 4
	b 1b
2:	blr

	.globl t_finish
t_finish:
	lis r6, t_result@ha
	addi r6, r6, t_result@l
	LI32 r7, T_MAGIC
	stw r7, T_R_MAGIC(r6)
#ifdef NGC_HW_WII
	lis r3, wii_lr@ha
	lwz r3, wii_lr@l(r3)
	mtlr r3
	blr

	.data
	.balign 4
wii_lr:
	.long 0
#else
	//done, emulator test mode stops on branch to self
	b .
#endif
