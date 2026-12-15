//pi interrupt controller , supervisor : intmr , intsr (rswst , the pi error bit latched by a bus error ,
//write 1 to clear) , external exception delivery (vector 0x500 , srr0 = next instruction , ee gating ,
//raised when intmr unmasks a pending cause) , fifo regs , and the test.h exception helpers (dec too)
//no oracle (gc hardware) , expected values from public pi register descriptions (yagcd) and the 750cl
//manual (external interrupt : asynchronous , srr0 = the next instruction to run , srr1 = msr bits)
//the bus error source : an uncached read of physical 0x10000000 (no device there on a gamecube) ,
//the same probe homebrew loaders use to tell a gamecube from a wii
//real hardware notes : intsr may also show device bits the loader left asserted , only bit 0 and
//rswst are checked ; the revision reg (0x2C) is nullGC's chosen value (PI_REVISION_VALUE)
//ngc-no-oracle
#include "test.h"

#define PI 0xCC003000
#define INTSR 0x00
#define INTMR 0x04
#define FIFO_BASE 0x0C
#define FIFO_END 0x10
#define FIFO_WPTR 0x14
#define REVISION 0x2C
#define RSWST 0x00010000
#define BUS_ERR 0xD0000000	//dbat1 : uncached , physical 0x10000000

	T_EXC_STUB 0x500
	T_EXC_STUB 0x900

	TEST_BEGIN

	//supervisor , ee off
	T_EE_OFF
	LI32 r31, PI
	T_EXC_ARM 0x500
	T_EXC_ARM 0x900

	//intmr : 14 cause bits
	li r9, -1
	stw r9, INTMR(r31)
	lwz r9, INTMR(r31)
	CHECK 1, r9, 0x3FFF
	li r9, 0
	stw r9, INTMR(r31)
	lwz r9, INTMR(r31)
	CHECK 2, r9, 0

	//intsr : reset switch released , pi error clear after an ack
	li r9, 1
	stw r9, INTSR(r31)
	lwz r9, INTSR(r31)
	rlwinm r9, r9, 0, 15, 15
	CHECK 3, r9, RSWST
	lwz r9, INTSR(r31)
	andi. r9, r9, 1
	CHECK 4, r9, 0
	//bus error latches bit 0 , writes of 0 keep it , 1 clears it
	LI32 r10, BUS_ERR
	lwz r9, 0(r10)
	sync
	lwz r9, INTSR(r31)
	andi. r9, r9, 1
	CHECK 5, r9, 1
	li r9, 0
	stw r9, INTSR(r31)
	lwz r9, INTSR(r31)
	andi. r9, r9, 1
	CHECK 6, r9, 1
	li r9, 1
	stw r9, INTSR(r31)
	lwz r9, INTSR(r31)
	andi. r9, r9, 1
	CHECK 7, r9, 0

	//pending + masked in , ee off : not taken
	li r9, 1
	stw r9, INTMR(r31)
	lwz r9, 0(r10)
	sync
	T_EXC_COUNT r9, 0x500
	CHECK 8, r9, 0
	//ee on : taken right after the mtmsr , srr0 = the next instruction , srr1[ee] set
	mfmsr r3
	ori r3, r3, T_MSR_EE
	mtmsr r3
1:	isync
	T_EXC_COUNT r9, 0x500
	CHECK 9, r9, 1
	LI32 r9, T_EXC_SLOT(0x500)
	lwz r9, T_X_SRR0(r9)
	LI32 r11, 1b
	CHECK_REG 10, r9, r11
	LI32 r9, T_EXC_SLOT(0x500)
	lwz r9, T_X_SRR1(r9)
	andi. r9, r9, T_MSR_EE
	CHECK 11, r9, T_MSR_EE
	//the stub returned w/ ee off
	mfmsr r9
	andi. r9, r9, T_MSR_EE
	CHECK 12, r9, 0

	//acked : ee on takes nothing
	li r9, 1
	stw r9, INTSR(r31)
	T_EE_ON
	nop
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 13, r9, 1

	//ee on , cause pending but masked : nothing , unmasking it takes it by the end of the sync/isync after the store
	//(asynchronous : srr0 is the store's next instruction , the isync or the one after it . nullGC delivers
	//interrupts between guest blocks , that is after the isync , or right after the store w/ --cpu-exact-events)
	li r9, 0
	stw r9, INTMR(r31)
	lwz r9, 0(r10)
	sync
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 14, r9, 1
	li r9, 1
	stw r9, INTMR(r31)
2:	sync
	isync
	T_EXC_COUNT r9, 0x500
	CHECK 15, r9, 2
	LI32 r9, T_EXC_SLOT(0x500)
	lwz r9, T_X_SRR0(r9)
	LI32 r11, 2b
	subf r9, r11, r9
	cmplwi r9, 8
	li r9, 0
	bgt 5f
	li r9, 1
5:	CHECK 16, r9, 1
	li r9, 1
	stw r9, INTSR(r31)
	li r9, 0
	stw r9, INTMR(r31)

	//decrementer through the same helpers
	li r9, 100
	mtdec r9
	T_EE_ON
	li r12, 0
3:	addi r12, r12, 1
	T_EXC_COUNT r9, 0x900
	cmpwi r9, 0
	bne 4f
	cmpwi r12, 10000
	blt 3b
4:	CHECK 17, r9, 1
	T_EE_OFF
	lis r9, 0x7FFF
	mtdec r9

	//fifo regs : 32 byte aligned addresses , the wptr keeps the wrap bit (26)
	LI32 r9, 0x00301234
	stw r9, FIFO_BASE(r31)
	lwz r9, FIFO_BASE(r31)
	CHECK 18, r9, 0x00301220
	LI32 r9, 0x0031FFFC
	stw r9, FIFO_END(r31)
	lwz r9, FIFO_END(r31)
	CHECK 19, r9, 0x0031FFE0
	LI32 r9, 0x04301000
	stw r9, FIFO_WPTR(r31)
	lwz r9, FIFO_WPTR(r31)
	CHECK 20, r9, 0x04301000

	//console revision
	lwz r9, REVISION(r31)
	CHECK 21, r9, 0x246500B1

	TEST_END
