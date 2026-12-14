//hw-tests apploader , nullGC's own (no nintendo code) , mkgcm.py puts it on the test discs
//apploader calling convention (public descriptions of the gamecube boot , in our words) :
//  the ipl loads it to 0x81200000 and calls its entry w/ r3/r4/r5 = where to store the init/main/close
//  function pointers , then init(r3 = a printf style report function) , then main(r3 = &dst ,
//  r4 = &len , r5 = &disc offset) until it returns 0 , doing the disc read main asked for after each
//  nonzero return , then close() , which returns the entry point the ipl jumps to
//this one asks for the main dol offset (header 0x420) , the dol header , then each section as it is
//(32 byte aligned addresses , checked by mkgcm.py) , the dol's own crt0 clears its bss
//it leaves a record at AP_MARK for the boot_disc test : call order , main calls , reads , report fn
#include "test.h"

#define AP_MARK 0x80002F00
#define AP_M_MAGIC 0x00		//'APLD'
#define AP_M_SEQ 0x04		//a nibble per step : entry 1 , init 2 , first main 3 , close 4 -> 0x1234
#define AP_M_MAINS 0x08		//main calls
#define AP_M_REPORT 0x0C	//report function init got
#define AP_M_READS 0x10		//reads asked for
#define AP_M_ENTRY 0x14		//entry close returned
#define AP_MAGIC 0x41504C44

	//r6 r7 , r7 = AP_MARK after
	.macro SEQ n
	LI32 r7, AP_MARK
	lwz r6, AP_M_SEQ(r7)
	slwi r6, r6, 4
	ori r6, r6, \n
	stw r6, AP_M_SEQ(r7)
	.endm

	.text
	.globl _start
_start:
	LI32 r6, ap_init
	stw r6, 0(r3)
	LI32 r6, ap_main
	stw r6, 0(r4)
	LI32 r6, ap_close
	stw r6, 0(r5)
	LI32 r7, AP_MARK
	LI32 r6, AP_MAGIC
	stw r6, AP_M_MAGIC(r7)
	li r6, 1
	stw r6, AP_M_SEQ(r7)
	li r6, 0
	stw r6, AP_M_MAINS(r7)
	stw r6, AP_M_REPORT(r7)
	stw r6, AP_M_READS(r7)
	stw r6, AP_M_ENTRY(r7)
	LI32 r7, ap_step
	stw r6, 0(r7)
	blr

ap_init:
	mflr r0
	LI32 r7, ap_lr
	stw r0, 0(r7)
	SEQ 2
	stw r3, AP_M_REPORT(r7)
	//report("...") , the ipl's one prints , nullGC's ignores it
	mtctr r3
	LI32 r3, ap_msg
	bctrl
	LI32 r7, ap_lr
	lwz r0, 0(r7)
	mtlr r0
	blr

ap_main:
	LI32 r7, AP_MARK
	lwz r6, AP_M_MAINS(r7)
	addi r8, r6, 1
	stw r8, AP_M_MAINS(r7)
	cmpwi r6, 0
	bne 1f
	SEQ 3
1:	LI32 r9, ap_step
	lwz r10, 0(r9)
	cmpwi r10, 0
	bne 2f
	//step 0 : the header block w/ the dol offset (0x420)
	LI32 r6, ap_hdr
	stw r6, 0(r3)
	li r6, 0x20
	stw r6, 0(r4)
	li r6, 0x420
	stw r6, 0(r5)
	li r6, 1
	stw r6, 0(r9)
	b ap_req
2:	cmpwi r10, 1
	bne 3f
	//step 1 : the dol header
	LI32 r6, ap_dol
	stw r6, 0(r3)
	li r6, 0x100
	stw r6, 0(r4)
	LI32 r8, ap_hdr
	lwz r6, 0(r8)
	stw r6, 0(r5)
	li r6, 2
	stw r6, 0(r9)
	b ap_req
	//steps 2.. : section step-2 (7 text , 11 data) , empty ones skipped
3:	addi r10, r10, -2
	LI32 r11, ap_dol
4:	cmpwi r10, 18
	bge 5f
	slwi r12, r10, 2
	add r12, r12, r11
	lwz r6, 0x90(r12)
	cmpwi r6, 0
	bne 6f
	addi r10, r10, 1
	b 4b
6:	stw r6, 0(r4)
	lwz r6, 0x48(r12)
	stw r6, 0(r3)
	lwz r6, 0(r12)
	LI32 r8, ap_hdr
	lwz r8, 0(r8)
	add r6, r6, r8
	stw r6, 0(r5)
	addi r10, r10, 3
	stw r10, 0(r9)
ap_req:
	LI32 r7, AP_MARK
	lwz r6, AP_M_READS(r7)
	addi r6, r6, 1
	stw r6, AP_M_READS(r7)
	li r3, 1
	blr
5:	li r3, 0
	blr

ap_close:
	SEQ 4
	LI32 r8, ap_dol
	lwz r3, 0xE0(r8)
	stw r3, AP_M_ENTRY(r7)
	blr

	.data
	.balign 32
ap_hdr:
	.space 0x20
ap_dol:
	.space 0x100
ap_step:
	.long 0
ap_lr:
	.long 0
ap_msg:
	.asciz "nullGC test apploader\n"
