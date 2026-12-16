//gx pe interrupts , token then draw done : a token interrupt still pending w/ msr[ee] off when the cpu
//sends a draw done is taken alone first , the finish comes as its own interrupt later . the handler acks
//the pe isr w/ the value it read (the status bits it saw , write 1 to clear) , so a finish already
//pending when the token one is taken would be acked w/ it and lost
//expected : pe isr / token / pi bits and write 1 to clear from the public pe/pi register descriptions
//(yagcd) ; no oracle
//nullgc's choice , not measured on hw : checks 3-6 need the draw done to signal some time after the
//cpu syncs w/ it (--pe-finish-delay , an empirical stand-in for the gp pipe) , so right after the
//flush only the token status is up and the token interrupt sees the token bit alone . they fail w/
//--pe-finish-delay 0
//gx_pe_irq_inline.S runs the same body w/ --gx-inline , this one w/ the threaded consumer
//ngc-no-oracle
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
//handler counts , by the status bits it saw : +0 none , +4 token , +8 finish , +12 both
#define CNT 0x80002800

	//real mode external interrupt handler : pe isr read , written back (acks what it saw) , counted
	.text
	.balign 4
pe_handler:
	mtspr 272, r3
	mtspr 273, r4
	mtspr 274, r5
	mfcr r5
	mtspr 275, r5
	lis r3, (GX_PE_REGS & 0x3FFFFFFF)@h
	ori r3, r3, (GX_PE_REGS & 0x3FFFFFFF)@l
	lhz r4, GX_PE_ISR(r3)
	sth r4, GX_PE_ISR(r3)
	andi. r4, r4, GX_ISR_TOKEN | GX_ISR_FINISH
	lis r3, (CNT & 0x3FFFFFFF)@h
	ori r3, r3, (CNT & 0x3FFFFFFF)@l
	lwzx r5, r3, r4
	addi r5, r5, 1
	stwx r5, r3, r4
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
	//both pe interrupts enabled , status clear , the pi passes both
	li r9, GX_ISR_TOKEN | GX_ISR_FINISH | GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	li r9, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	stw r9, GX_PI_INTMR(r26)
	T_EXC_INSTALL 0x500, pe_handler

	GX_FIFO_INIT FIFO, FIFO_SIZE

	//token interrupt , ee off : the cpu polls the token reg (the sdk's draw sync wait)
	GX_TOKEN_INT 0x1234
	GX_WAIT_TOKEN 0x1234
	CHECK 1, r3, 0x1234
	lhz r9, GX_PE_ISR(r31)
	andi. r9, r9, GX_ISR_TOKEN | GX_ISR_FINISH
	CHECK 2, r9, GX_ISR_TOKEN

	//draw done right behind it , still w/ ee off
	GX_DRAW_DONE
	lhz r9, GX_PE_ISR(r31)
	andi. r9, r9, GX_ISR_TOKEN | GX_ISR_FINISH
	CHECK 3, r9, GX_ISR_TOKEN

	//ee on : the token interrupt , then the finish one
	T_EE_ON
	LI32 r9, GX_TIMEOUT
	mtctr r9
1:	lwz r9, 8(r25)
	lwz r10, 12(r25)
	or. r9, r9, r10
	bne 2f
	bdnz 1b
2:	T_EE_OFF
	lwz r9, 4(r25)
	CHECK 4, r9, 1
	lwz r9, 8(r25)
	CHECK 5, r9, 1
	lwz r9, 12(r25)
	CHECK 6, r9, 0
	lwz r9, 0(r25)
	CHECK 7, r9, 0
	lhz r9, GX_PE_ISR(r31)
	andi. r9, r9, GX_ISR_TOKEN | GX_ISR_FINISH
	CHECK 8, r9, 0

	//draw done polled again (finish shows up later , then acks)
	li r9, 0
	stw r9, GX_PI_INTMR(r26)
	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 9, r3, 1
	lhz r9, GX_PE_ISR(r31)
	andi. r9, r9, GX_ISR_TOKEN | GX_ISR_FINISH
	CHECK 10, r9, 0

	TEST_END
