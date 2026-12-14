//vi timing , supervisor : beam counters (vct/hct) , line/frame/field rates measured w/ the time base ,
//display interrupts (status , enable , write 0 to ack , pi intsr vi bit , exception 0x500) , interlaced
//and progressive frames , the 54 mhz sample clock , pal
//no oracle (gc hardware) , expected values from public vi register descriptions (yagcd , the libogc
//mode tables for the reg values of the standard modes) , worked out here :
//  the vi counts samples at 13.5 mhz (27 mhz domain / 2 , or 27 mhz w/ the 54 mhz clock select) , a line
//  is 2 half lines of hlw (HTR0 8:0) samples , a field is 3*equ + prb + 2*acv + psb half lines (equ/acv
//  from VTR , prb/psb from VTO for the odd field , VTE for the even one) , vct counts the lines of the
//  whole frame from 1 (both fields when interlaced) , hct the samples of the line from 1
//  the time base runs at bus/4 = 40.5 mhz , so a 13.5 mhz sample is 3 ticks
//  ntsc 480i : hlw 429 , 858 samples a line = 2574 ticks , 525 half lines a field , frame 525 lines
//  pal 576i : hlw 432 , 864 samples = 2592 ticks , 625 half lines a field , frame 625 lines
//real hardware notes : polling an uncached vi reg takes some bus cycles , the tolerances allow for it
//ngc-no-oracle
#include "test.h"

#define VI 0xCC002000
#define VTR 0x00
#define DCR 0x02
#define HTR0 0x04
#define VTO 0x0C
#define VTE 0x10
#define VCT 0x2C
#define HCT 0x2E
#define DI0 0x30
#define DI1 0x34
#define DI2 0x38
#define DI3 0x3C
#define VICLK 0x6C
#define PI 0xCC003000
#define INTSR 0x00
#define INTMR 0x04
#define PI_VI 0x100

#define DI_ENB 0x10000000
#define DI_INT 0x80000000

	//reg in [lo , hi] , else logged w/ the nearest bound as the expected value
	.macro RANGE id, reg, lo, hi
	mr r22, \reg
	LI32 r21, \lo
	cmpw r22, r21
	bge 1f
	mr r22, r21
1:	LI32 r21, \hi
	cmpw r22, r21
	ble 2f
	mr r22, r21
2:	CHECK_REG \id, \reg, r22
	.endm

	//waits until the beam enters line n (first leaving it if it is there) , r24 = vct , r23 = tbl right after
	.macro WAIT_LINE n
	LI32 r25, 0x01000000
	mtctr r25
1:	lhz r24, VCT(r31)
	cmpwi r24, \n
	bne 2f
	bdnz 1b
2:	lhz r24, VCT(r31)
	cmpwi r24, \n
	beq 3f
	bdnz 2b
3:	mftb r23
	.endm

	//waits until 0x500 was taken n times
	.macro WAIT_EXC n
	LI32 r25, 0x01000000
	mtctr r25
1:	T_EXC_COUNT r24, 0x500
	cmpwi r24, \n
	bge 2f
	bdnz 1b
2:
	.endm

	.macro W32 off, val
	LI32 r9, \val
	stw r9, \off(r31)
	.endm

	.macro W16 off, val
	li r9, \val
	sth r9, \off(r31)
	.endm

	//r9 <- tbl of the last 0x500
	.macro EXC_TBL reg
	LI32 \reg, T_EXC_SLOT(0x500)
	lwz \reg, T_X_TBL(\reg)
	.endm

	//vi off (reset) , display interrupts off and acked , then a mode : vtr , htr0 , vto , vte , clk , dcr
	.macro MODE vtr, htr0, vto, vte, clk, dcr
	W16 DCR, 2
	W32 DI0, 0
	W32 DI1, 0
	W32 DI2, 0
	W32 DI3, 0
	W16 VTR, \vtr
	W32 HTR0, \htr0
	W32 VTO, \vto
	W32 VTE, \vte
	W16 VICLK, \clk
	W16 DCR, \dcr
	.endm

	T_EXC_STUB 0x500

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, VI
	LI32 r30, PI
	T_EXC_ARM 0x500
	li r9, 0
	stw r9, INTMR(r30)

	//ntsc 480i
	MODE 0x0F06, 0x476901AD, 0x00030018, 0x00020019, 0, 1
	lhz r9, VCT(r31)
	RANGE 1, r9, 1, 525
	lhz r9, HCT(r31)
	RANGE 2, r9, 1, 858
	//a line edge : hct just restarted
	WAIT_LINE 10
	lhz r9, HCT(r31)
	RANGE 3, r9, 1, 40
	//100 lines = 257400 ticks
	WAIT_LINE 100
	mr r26, r23
	WAIT_LINE 200
	subf r9, r26, r23
	RANGE 4, r9, 257400 - 1300, 257400 + 1300
	//a frame (2 fields) = 525 lines = 1351350 ticks
	WAIT_LINE 50
	mr r26, r23
	WAIT_LINE 50
	subf r9, r26, r23
	RANGE 5, r9, 1351350 - 1300, 1351350 + 1300
	//vct runs over the whole frame , 525 then 1
	WAIT_LINE 525
	WAIT_LINE 1
	CHECK 6, r24, 1

	//display interrupt 0 at line 100 , sample 1 : status , intsr , exception
	li r9, PI_VI
	stw r9, INTMR(r30)
	WAIT_LINE 50
	W32 DI0, DI_ENB | (100 << 16) | 1
	lwz r9, DI0(r31)
	CHECK 7, r9, DI_ENB | (100 << 16) | 1
	T_EE_ON
	WAIT_EXC 1
	lhz r9, VCT(r31)
	RANGE 8, r9, 100, 101
	CHECK 9, r24, 1
	lwz r9, DI0(r31)
	CHECK 10, r9, DI_INT | DI_ENB | (100 << 16) | 1
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_VI
	CHECK 11, r9, PI_VI
	//the stub returned w/ ee off , writing the status bit as 0 acks it
	W16 DI0, 0x1064
	lwz r9, DI0(r31)
	CHECK 12, r9, DI_ENB | (100 << 16) | 1
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_VI
	CHECK 13, r9, 0
	//once a frame : the next one is 1351350 ticks later
	EXC_TBL r26
	T_EE_ON
	WAIT_EXC 2
	EXC_TBL r9
	subf r9, r26, r9
	RANGE 14, r9, 1351350 - 200, 1351350 + 200
	W32 DI0, DI_ENB | (100 << 16) | 1

	//display interrupt 1 in the second field , mid line 300 (sample 430) : 200 lines + 429 samples
	//after DI0 = (200*858 + 429) * 3 = 516087 ticks
	W32 DI1, DI_ENB | (300 << 16) | 430
	T_EE_ON
	WAIT_EXC 3
	lwz r9, DI1(r31)
	CHECK 15, r9, DI_INT | DI_ENB | (300 << 16) | 430
	//it comes in the same frame as the second DI0 (the beam was just past line 100)
	EXC_TBL r9
	subf r9, r26, r9
	RANGE 16, r9, 1351350 + 516087 - 200, 1351350 + 516087 + 200
	//disabled : status cleared , no line
	W32 DI1, 0
	lwz r9, INTSR(r30)
	andi. r9, r9, PI_VI
	CHECK 17, r9, 0

	//ntsc 240p : progressive (nin) , 526 half lines a field = 263 lines , every field is a frame
	MODE 0x0F06, 0x476901AD, 0x00040018, 0x00040018, 0, 5
	WAIT_LINE 263
	WAIT_LINE 1
	CHECK 18, r24, 1
	W32 DI0, DI_ENB | (100 << 16) | 1
	T_EE_ON
	WAIT_EXC 4
	W16 DI0, 0x1064
	EXC_TBL r26
	T_EE_ON
	WAIT_EXC 5
	EXC_TBL r9
	subf r9, r26, r9
	//263 * 2574
	RANGE 19, r9, 676962 - 200, 676962 + 200
	W32 DI0, 0

	//480p : 54 mhz clock , equ 12 , acv 480 , 1050 half lines = 525 lines of 858 samples at 27 mhz
	MODE 0x1E0C, 0x476901AD, 0x00060030, 0x00060030, 1, 5
	WAIT_LINE 100
	mr r26, r23
	WAIT_LINE 200
	subf r9, r26, r23
	//100 * 858 * 1.5
	RANGE 20, r9, 128700 - 700, 128700 + 700
	WAIT_LINE 525
	WAIT_LINE 1
	CHECK 21, r24, 1

	//pal 576i : equ 5 , acv 287 , hlw 432 , fields 15+35+574+1 / 15+36+574+0 = 625 half lines
	MODE 0x11F5, 0x4B6A01B0, 0x00010023, 0x00000024, 0, 0x101
	W32 DI0, DI_ENB | (20 << 16) | 1
	T_EE_ON
	WAIT_EXC 6
	W16 DI0, 0x1014
	EXC_TBL r26
	T_EE_ON
	WAIT_EXC 7
	EXC_TBL r9
	subf r9, r26, r9
	//625 * 2592
	RANGE 22, r9, 1620000 - 200, 1620000 + 200
	W32 DI0, 0
	WAIT_LINE 625
	WAIT_LINE 1
	CHECK 23, r24, 1

	//nothing else came in
	T_EE_OFF
	T_EXC_COUNT r9, 0x500
	CHECK 24, r9, 7
	li r9, 0
	stw r9, INTMR(r30)

	TEST_END
