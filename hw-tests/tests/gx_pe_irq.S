//gx pe interrupts , token then draw done , both pending before the cpu takes either (msr[ee] off)
//measured on a wii : the pe isr status bits always read 0 , a pending one shows on its pi line while it is enabled , it
//stays pending while disabled , writing 1 acks that one only . so a handler that writes back what it read | its own bit
//acks the token and the finish still comes as its own interrupt
//the token goes out as the sdk does it , bp 0x48 then 0x47 w/ the same value
//passes w/ any --pe-finish-delay (gx_pe_irq_nodelay : 0)
//gx_pe_irq_inline.S runs the same body w/ --gx-inline , this one w/ the threaded consumer
//ngc-no-oracle
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
//handler counts : +0 neither line up , +4 token , +8 finish ; +12 the lines the first one saw
#define CNT 0x80002800

	//real mode external interrupt handler : one source a time , the token first , acked by a read modify write
	.text
	.balign 4
pe_handler:
	mtspr 272, r3
	mtspr 273, r4
	mtspr 274, r5
	mfcr r5
	mtspr 275, r5
	lis r3, (GX_PI_REGS & 0x3FFFFFFF)@h
	ori r3, r3, (GX_PI_REGS & 0x3FFFFFFF)@l
	lwz r4, GX_PI_INTSR(r3)
	lis r3, (CNT & 0x3FFFFFFF)@h
	ori r3, r3, (CNT & 0x3FFFFFFF)@l
	lwz r5, 12(r3)
	cmpwi r5, 0
	bne 1f
	andi. r5, r4, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	stw r5, 12(r3)
1:	andi. r5, r4, GX_PI_INT_PE_TOKEN
	li r5, GX_ISR_TOKEN
	bne 2f
	andi. r5, r4, GX_PI_INT_PE_FINISH
	li r5, GX_ISR_FINISH
	bne 2f
	li r5, 0
2:	lwzx r4, r3, r5
	addi r4, r4, 1
	stwx r4, r3, r5
	//a line that doesn't go away : back w/ ee off , not a storm
	cmpwi r4, 16
	blt 3f
	mfsrr1 r4
	rlwinm r4, r4, 0, 17, 15
	mtsrr1 r4
3:
	lis r3, (GX_PE_REGS & 0x3FFFFFFF)@h
	ori r3, r3, (GX_PE_REGS & 0x3FFFFFFF)@l
	lhz r4, GX_PE_ISR(r3)
	or r4, r4, r5
	sth r4, GX_PE_ISR(r3)
	mfspr r5, 275
	mtcr r5
	mfspr r5, 274
	mfspr r4, 273
	mfspr r3, 272
	rfi

	TEST_BEGIN
	T_EE_OFF
	LI32 r31, GX_PE_REGS
	LI32 r26, GX_PI_REGS
	LI32 r25, CNT
	li r9, 0
	stw r9, 0(r25)
	stw r9, 4(r25)
	stw r9, 8(r25)
	stw r9, 12(r25)
	//both pe interrupts enabled , status clear , the pi passes both ; after the reset , it sets the pe enables to
	//finish only (measured , docs/hw/GX_CP.md)
	li r9, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	stw r9, GX_PI_INTMR(r26)
	T_EXC_INSTALL 0x500, pe_handler

	GX_RESET
	li r9, GX_ISR_TOKEN | GX_ISR_FINISH | GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	GX_FIFO_INIT FIFO, FIFO_SIZE

	//token interrupt , ee off : the cpu polls the token reg (the sdk's draw sync wait) , the draw done right behind it
	GX_TOKEN_INT 0x1234
	GX_TOKEN 0x1234
	GX_DRAW_DONE
	GX_WAIT_TOKEN 0x1234
	CHECK 1, r3, 0x1234
	LI32 r9, GX_TIMEOUT
	mtctr r9
1:	GX_PE_LINES r10
	andi. r9, r10, GX_PI_INT_PE_FINISH
	bne 2f
	bdnz 1b
2:	CHECK 2, r10, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	//only the enables read back
	lhz r9, GX_PE_ISR(r31)
	CHECK 3, r9, GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	//disabled : the lines drop , both stay pending
	li r9, 0
	sth r9, GX_PE_ISR(r31)
	GX_PE_LINES r9
	CHECK 4, r9, 0
	lhz r9, GX_PE_ISR(r31)
	CHECK 5, r9, 0
	li r9, GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	GX_PE_LINES r9
	CHECK 6, r9, GX_PI_INT_PE_FINISH
	li r9, GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	GX_PE_LINES r9
	CHECK 7, r9, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH

	//ee on : the token interrupt , then the finish one
	T_EE_ON
	LI32 r9, GX_TIMEOUT
	mtctr r9
1:	lwz r9, 8(r25)
	cmpwi r9, 0
	bne 2f
	bdnz 1b
2:	T_EE_OFF
	lwz r9, 12(r25)
	CHECK 8, r9, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	lwz r9, 4(r25)
	CHECK 9, r9, 1
	lwz r9, 8(r25)
	CHECK 10, r9, 1
	lwz r9, 0(r25)
	CHECK 11, r9, 0
	GX_PE_LINES r9
	CHECK 12, r9, 0

	//draw done polled , masked in the pi
	li r9, 0
	stw r9, GX_PI_INTMR(r26)
	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 13, r3, 1
	GX_PE_LINES r9
	CHECK 14, r9, 0
	lhz r9, GX_PE_ISR(r31)
	CHECK 15, r9, GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN

	TEST_END
