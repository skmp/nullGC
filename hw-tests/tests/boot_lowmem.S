//the low memory a boot leaves before the title's os installs its exception handlers , disc boot (the
//hw-tests apploader loads this dol) : retail apploaders and early os code take a system call (the os
//uses sc as a full sync point) and may see a decrementer exception before any handler of their own is in
//  sc : comes back right after the sc , msr as it was , srr0 = the next instruction (750cl manual :
//       sc sets srr0 to the instruction after it , srr1 to the msr , rfi restores both)
//  dec : w/ ee on and the decrementer gone negative the exception is taken once and returns into
//        the spin loop it hit , the loop runs to its end
//no oracle (supervisor , the vectors are what the boot leaves)
//real hardware notes : what the ipl leaves at the vectors is the ipl's ; this checks the architectural
//minimum titles need (a system call returns) , the dec part only holds if the ipl's dec vector returns
//ngc-no-oracle
//ngc-gcm: --id NGCL01 --name boot_lowmem
#include "test.h"

	TEST_BEGIN

	//sc w/ ee off : back at the next instruction , registers and msr kept
	T_EE_OFF
	li r9, 0
	mtsrr0 r9
	mfmsr r20
	LI32 r21, 0x12345678
	LI32 r22, sc_next
	sc
sc_next:
	mfmsr r9
	CHECK_REG 1, r9, r20
	CHECK 2, r21, 0x12345678
	mfsrr0 r9
	CHECK_REG 3, r9, r22
	//twice more , it keeps working
	li r23, 0
	sc
	addi r23, r23, 1
	sc
	addi r23, r23, 1
	CHECK 4, r23, 2

	//decrementer : negative after ~100 ticks , ee on while spinning , taken once , back in the loop
	li r9, 0
	mtsrr0 r9
	li r9, 100
	mtdec r9
	T_EE_ON
	LI32 r24, dec_loop
	LI32 r25, dec_end
	lis r26, 1
	mtctr r26
dec_loop:
	bdnz dec_loop
dec_end:
	T_EE_OFF
	//the loop ran out (ctr 0) , srr0 points into it
	mfctr r9
	CHECK 5, r9, 0
	mfsrr0 r9
	li r10, 0
	cmplw r9, r24
	blt 1f
	cmplw r9, r25
	bgt 1f
	li r10, 1
1:	CHECK 6, r10, 1
	//the decrementer went on counting down past 0
	mfdec r9
	srwi r9, r9, 31
	CHECK 7, r9, 1

	TEST_END
