//gx cp fifo , supervisor : commands through the gather pipe into a linked cp fifo , pe token (bp 0x47 , no
//interrupt) and token interrupt (bp 0x48) , draw done (bp 0x45) polled and as an external interrupt ,
//cp sr idle + rptr == wptr + distance 0 after a drain , vertex data skipped by the vcd/vat sizes (direct ,
//index8/16 , matrix indices , nbt) , xf loads (multi word , indexed) , display lists (a nested call is dropped) ,
//the cp breakpoint (sr bit , cp interrupt line , stops before the next command , clearing it resumes) ,
//a 1k fifo wrapped ~5 times w/ commands across the ring end (back pressure / bounce buffer)
//no oracle (gc hardware) , expected values from public cp/pe/pi register and command descriptions (yagcd) ;
//real hardware notes : the 1k fifo and a breakpoint inside a running fifo are legal but unusual setups ,
//the vertex draws go to a gp w/ the default state (nothing visible is checked)
//gx_fifo_inline.S runs the same body w/ --gx-inline , this one w/ the threaded consumer
//ngc-no-oracle
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define SMALL 0x00420000
#define SMALL_SIZE 0x400
#define DL1 0x00410000
#define DL2 0x00410100
#define DL3 0x00410200
#define ARR 0x00410400
#define CACHED 0x80000000

	T_EXC_STUB 0x500

	//dl bytes : r29 = cached write pointer
	.macro DB v
	li r8, (\v) & 0xFF
	stb r8, 0(r29)
	addi r29, r29, 1
	.endm
	.macro DW v
	LI32 r8, \v
	stw r8, 0(r29)
	addi r29, r29, 4
	.endm
	//flushes [r28 , r29) to ram
	.macro DL_FLUSH
	mr r8, r28
1:	dcbf 0, r8
	addi r8, r8, 32
	cmplw r8, r29
	blt 1b
	sync
	.endm

	TEST_BEGIN
	T_EE_OFF
	LI32 r31, GX_PE_REGS
	LI32 r27, GX_CP_REGS
	LI32 r26, GX_PI_REGS
	//pe status clear , both enabled : pending shows on the pi lines , the status bits read 0 (all masked in the pi)
	//after the reset , it sets the pe enables to finish only (measured , docs/hw/GX_CP.md)
	li r9, 0
	stw r9, GX_PI_INTMR(r26)
	GX_RESET
	li r9, GX_ISR_TOKEN | GX_ISR_FINISH | GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)

	GX_FIFO_INIT FIFO, FIFO_SIZE

	//bp 0x47 : token reg , no interrupt
	GX_TOKEN 0x1234
	GX_WAIT_TOKEN 0x1234
	CHECK 1, r3, 0x1234
	GX_PE_LINES r9
	CHECK 2, r9, 0

	//bp 0x48 : the token interrupt , acked by 1 . the token reg keeps what 0x47 wrote (measured on a wii) , a draw
	//done behind it shows when it got there
	GX_TOKEN_INT 0x5678
	GX_DRAW_DONE
	GX_WAIT_FINISH
	lhz r9, GX_PE_TOKEN(r31)
	CHECK 3, r9, 0x1234
	GX_PE_LINES r9
	CHECK 4, r9, GX_PI_INT_PE_TOKEN
	li r9, GX_ISR_TOKEN | GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	GX_PE_LINES r9
	CHECK 5, r9, 0

	//bp 0x45 : finish
	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 6, r3, 1

	//drained : idle bits , rptr == wptr , distance 0
	GX_WAIT_IDLE
	andi. r9, r3, GX_SR_RD_IDLE | GX_SR_CMD_IDLE
	CHECK 7, r9, GX_SR_RD_IDLE | GX_SR_CMD_IDLE
	lhz r9, GX_CP_RPTR(r27)
	lhz r10, GX_CP_RPTR+2(r27)
	insrwi r9, r10, 16, 0
	lhz r11, GX_CP_WPTR(r27)
	lhz r10, GX_CP_WPTR+2(r27)
	insrwi r11, r10, 16, 0
	CHECK_REG 8, r9, r11
	lhz r9, GX_CP_DIST(r27)
	lhz r10, GX_CP_DIST+2(r27)
	or r9, r9, r10
	CHECK 9, r9, 0
	//the pi wptr moved along (all bursts so far : a multiple of 32 past the base)
	lwz r9, GX_PI_FIFO_WPTR(r26)
	CHECK_REG 10, r9, r11

	//finish as an external interrupt : pe enable , pi mask , ee
	T_EXC_ARM 0x500
	li r9, GX_ISR_FINISH_EN
	sth r9, GX_PE_ISR(r31)
	li r9, GX_PI_INT_PE_FINISH
	stw r9, GX_PI_INTMR(r26)
	T_EE_ON
	GX_DRAW_DONE
	LI32 r9, GX_TIMEOUT
	mtctr r9
1:	T_EXC_COUNT r9, 0x500
	cmpwi r9, 0
	bne 2f
	bdnz 1b
2:	T_EE_OFF
	CHECK 11, r9, 1
	lwz r9, GX_PI_INTSR(r26)
	andi. r9, r9, GX_PI_INT_PE_FINISH
	CHECK 12, r9, GX_PI_INT_PE_FINISH
	li r9, GX_ISR_FINISH
	sth r9, GX_PE_ISR(r31)
	lwz r9, GX_PI_INTSR(r26)
	andi. r9, r9, GX_PI_INT_PE_FINISH
	CHECK 13, r9, 0
	li r9, 0
	stw r9, GX_PI_INTMR(r26)

	//vertex data : vat 0 pos f32 xyz + clr0 rgba8 direct (16 bytes)
	GX_CP 0x50, (1 << 9) | (1 << 13)
	GX_CP 0x60, 0
	GX_CP 0x70, 1 | (4 << 1) | (1 << 13) | (5 << 14)
	//a vat a write right before a draw lands after it (measured , docs/hw/GX_CP.md)
	GX_NOP
	GX_DRAW GX_TRIS, 0, 3
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_U32 0xFF0000FF
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_U32 0x00FF00FF
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_U32 0x0000FFFF
	GX_TOKEN 0x0101
	GX_WAIT_TOKEN 0x0101
	CHECK 14, r3, 0x0101

	//vat 1 : pnmtx idx (1) , tex0 mtx idx (1) , pos index16 (2) , nrm nbt s8 direct (9) , clr0 rgb565 (2) ,
	//clr1 index8 (1) , tex0 s16 st direct (4) , tex1 index16 (2) , tex2 u8 s direct (1) = 23 bytes , a quad + a fan
	GX_CP 0x50, 1 | (1 << 1) | (3 << 9) | (1 << 11) | (1 << 13) | (2 << 15)
	GX_CP 0x60, 1 | (3 << 2) | (1 << 4)
	GX_CP 0x71, (1 << 9) | (1 << 10) | (0 << 14) | (1 << 21) | (3 << 22)
	GX_CP 0x81, 1 | (3 << 1) | (0 << 9) | (0 << 10)
	GX_CP 0x91, 0
	GX_DRAW GX_QUADS, 1, 4
	.rept 4
	GX_U8 3
	GX_U8 30
	GX_U16 7
	.rept 9
	GX_U8 0x40
	.endr
	GX_U16 0xF800
	GX_U8 2
	GX_U16 0x0100
	GX_U16 0x0080
	GX_U16 5
	GX_U8 9
	.endr
	//all bytes 0x10 : a parse w/ a wrong size runs into xf loads that eat the token after it
	GX_DRAW GX_FAN, 1, 3
	.rept 3 * 23
	GX_U8 0x10
	.endr
	GX_TOKEN 0x0202
	GX_WAIT_TOKEN 0x0202
	CHECK 15, r3, 0x0202

	//nbt w/ an index per vector (vat 2 : nrm index8 , nbt , index3) : 3 bytes + pos index8 (1)
	GX_CP 0x50, (2 << 9) | (2 << 11)
	GX_CP 0x60, 0
	GX_CP 0x72, (1 << 9) | (1 << 10) | (1 << 31)
	GX_NOP
	GX_DRAW GX_POINTS, 2, 5
	.rept 5 * 4
	GX_U8 0x10
	.endr
	GX_TOKEN 0x0333
	GX_WAIT_TOKEN 0x0333
	CHECK 32, r3, 0x0333
	//a draw w/ no vertex data at all , then 0 vertices
	GX_CP 0x50, 0
	GX_DRAW GX_LINES, 3, 2
	GX_DRAW GX_TRIS, 0, 0
	GX_TOKEN 0x0303
	GX_WAIT_TOKEN 0x0303
	CHECK 16, r3, 0x0303

	//xf : one reg , 16 words , indexed (array 12 base/stride)
	GX_XF 0x1009, 1
	GX_XF_N 0x0000, 16
	.rept 16
	GX_F32 1.5
	.endr
	GX_CP 0xAC, ARR
	GX_CP 0xBC, 48
	GX_XF_INDX 0, 2, 0x0030, 12
	GX_XF_INDX 3, 0, 0x0400, 9
	GX_INVAL_VTX
	GX_TOKEN 0x0404
	GX_WAIT_TOKEN 0x0404
	CHECK 17, r3, 0x0404

	//display lists : dl1 = token 0x3333 ; dl2 = token 0x4444 , call dl3 (dropped) ; dl3 = token 0x5555
	LI32 r28, CACHED + DL1
	mr r29, r28
	DB 0x61
	DW 0x47003333
	.rept 27
	DB 0
	.endr
	DL_FLUSH
	LI32 r28, CACHED + DL2
	mr r29, r28
	DB 0x61
	DW 0x47004444
	DB 0x40
	DW DL3
	DW 32
	.rept 32 + 18
	DB 0
	.endr
	DL_FLUSH
	LI32 r28, CACHED + DL3
	mr r29, r28
	DB 0x61
	DW 0x47005555
	.rept 27
	DB 0
	.endr
	DL_FLUSH
	GX_CALL_DL DL1, 32
	GX_FLUSH
	GX_WAIT_TOKEN 0x3333
	CHECK 18, r3, 0x3333
	GX_CALL_DL DL2, 64
	GX_TOKEN 0x0505
	GX_WAIT_TOKEN 0x0505
	GX_CALL_DL DL2, 64
	GX_FLUSH
	GX_WAIT_IDLE
	lhz r9, GX_PE_TOKEN(r31)
	CHECK 19, r9, 0x4444

	//breakpoint at the start of the 2nd burst from here : burst 1 runs , burst 2 waits
	GX_FLUSH
	GX_WAIT_IDLE
	lwz r9, GX_PI_FIFO_WPTR(r26)
	clrlwi r9, r9, 6
	addi r9, r9, 32
	GX_SET_BP_R r9
	GX_TOKEN 0x6001
	GX_TOKEN 0x6002
	GX_WAIT_SR GX_SR_BP, GX_SR_BP
	andi. r9, r3, GX_SR_BP
	CHECK 20, r9, GX_SR_BP
	lhz r9, GX_PE_TOKEN(r31)
	CHECK 21, r9, 0x6001
	lwz r9, GX_PI_INTSR(r26)
	andi. r9, r9, GX_PI_INT_CP
	CHECK 22, r9, GX_PI_INT_CP
	//still parked
	lhz r9, GX_CP_SR(r27)
	andi. r9, r9, GX_SR_BP
	CHECK 23, r9, GX_SR_BP
	//breakpoint off : the line drops , burst 2 runs
	GX_CP_CR_SET GX_CR_RD_EN | GX_CR_LINK
	GX_WAIT_TOKEN 0x6002
	CHECK 24, r3, 0x6002
	lhz r9, GX_CP_SR(r27)
	andi. r9, r9, GX_SR_BP
	CHECK 25, r9, 0
	lwz r9, GX_PI_INTSR(r26)
	andi. r9, r9, GX_PI_INT_CP
	CHECK 26, r9, 0

	//1k fifo : 1000 5 byte bp writes (token = i) , then 40 16 word xf loads (69 bytes) , both across the end
	GX_FLUSH
	GX_WAIT_IDLE
	GX_FIFO_INIT SMALL, SMALL_SIZE
	//command 205 (ring offset 1020) is the first across the end
	li r9, 1
1:	GX_BP_R 0x47, r9
	addi r9, r9, 1
	cmpwi r9, 205
	ble 1b
	GX_FILL_ADD (205 * 5) - 5
	GX_FLUSH
	GX_WAIT_TOKEN 205
	CHECK 33, r3, 205
	li r9, 206
1:	GX_BP_R 0x47, r9
	addi r9, r9, 1
	cmpwi r9, 1000
	ble 1b
	GX_FILL_ADD (795 * 5) - 5
	GX_FLUSH
	GX_WAIT_TOKEN 1000
	CHECK 27, r3, 1000
	li r10, 40
2:	GX_XF_N 0x0040, 16
	.rept 16
	GX_U32R r10
	.endr
	addic. r10, r10, -1
	bne 2b
	GX_FILL_ADD (40 * 69) - 69
	GX_TOKEN 0x7777
	GX_WAIT_TOKEN 0x7777
	CHECK 28, r3, 0x7777
	GX_WAIT_IDLE
	andi. r9, r3, GX_SR_RD_IDLE | GX_SR_CMD_IDLE
	CHECK 29, r9, GX_SR_RD_IDLE | GX_SR_CMD_IDLE
	lhz r9, GX_CP_DIST(r27)
	CHECK 30, r9, 0
	//the pointers wrapped back into the ring
	lhz r9, GX_CP_RPTR(r27)
	lhz r10, GX_CP_RPTR+2(r27)
	insrwi r9, r10, 16, 0
	LI32 r10, SMALL
	subf r9, r10, r9
	cmplwi r9, SMALL_SIZE
	li r9, 0
	bge 3f
	li r9, 1
3:	CHECK 31, r9, 1

	TEST_END
