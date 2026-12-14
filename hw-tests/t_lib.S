//shared check routine, only uses ops the interpreter already has
#include "test.h"

	.text
	.globl t_check
//r3 actual, r4 expected, r5 id; clobbers r6-r8, cr0
t_check:
	lis r6, t_result@ha
	addi r6, r6, t_result@l
	lwz r7, T_R_TOTAL(r6)
	addi r7, r7, 1
	stw r7, T_R_TOTAL(r6)
	cmpw r3, r4
	bne 1f
	lwz r7, T_R_PASSED(r6)
	addi r7, r7, 1
	stw r7, T_R_PASSED(r6)
	blr
1:	lwz r7, T_R_FAILED(r6)
	addi r8, r7, 1
	stw r8, T_R_FAILED(r6)
	cmpwi r7, 0
	bne 2f
	stw r5, T_R_FIRST(r6)
2:	cmplwi r7, T_LOG_MAX
	bge 3f
	mulli r7, r7, 12
	add r7, r7, r6
	stw r5, T_R_LOG+0(r7)
	stw r3, T_R_LOG+4(r7)
	stw r4, T_R_LOG+8(r7)
3:	blr
