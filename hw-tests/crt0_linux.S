//linux ppc32 user mode entry, same test bodies run under qemu-ppc as an oracle
#include "test.h"

	.bss
	.balign 32
	.globl t_result
t_result:
	.space T_R_SIZE

	.text
	.globl _start
_start:
	b test_body

	.globl t_finish
t_finish:
	lis r6, t_result@ha
	addi r6, r6, t_result@l
	LI32 r7, T_MAGIC
	stw r7, T_R_MAGIC(r6)
	bl t_report
	b .
