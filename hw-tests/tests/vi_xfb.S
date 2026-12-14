//vi xfb scanout , supervisor : a yuyv test frame in ram , shown as ntsc 480i from one frame buffer (top
//field = TFBL , bottom = BFBL one line further , stride 2 lines) , then as 240p w/ a pixel offset (xof)
//and a narrower fetch , the fields' crc32s (--frame-crc) must be the ones tools/vi_xfb_ref.py computes
//no oracle (gc hardware) , register meanings from public vi descriptions (yagcd) :
//  TFBL/BFBL : fbb 23:0 , xof 27:24 (pixels skipped at the start of each line) , poff 28 (fbb = addr>>5)
//  HSW : std 7:0 (line to line step , 32 byte units) , wpl 14:8 (pixels fetched per line , 16 units)
//  VTR acv : lines per field
//the frame : 640x480 at physical 0x00400000 , 1280 bytes a line , pixel pair p of line y is
//  y0 = 2p+y , u = p^y , y1 = 2p+1+y , v = p+3y (each & 0xFF)
//real hardware : the screen shows the pattern , the crcs are nullGC's (checked against the python model)
//ngc-no-oracle
//ngc-args: --frame-crc
//ngc-expect-stdout: vi: field [0-9]+ crc 0x33C4F107
//ngc-expect-stdout: vi: field [0-9]+ crc 0x1E66C95F
//ngc-expect-stdout: vi: field [0-9]+ crc 0xA5BED74D
#include "test.h"

#define VI 0xCC002000
#define VTR 0x00
#define DCR 0x02
#define HTR0 0x04
#define VTO 0x0C
#define VTE 0x10
#define TFBL 0x1C
#define BFBL 0x24
#define VCT 0x2C
#define HSW 0x48
#define VICLK 0x6C

#define FB 0x00400000
#define FB_U 0xC0400000	//uncached
#define POFF 0x10000000

	//waits until the beam enters line n (first leaving it if it is there) , r24 = vct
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
3:
	.endm

	.macro W32 off, val
	LI32 r9, \val
	stw r9, \off(r31)
	.endm

	.macro W16 off, val
	li r9, \val
	sth r9, \off(r31)
	.endm

	TEST_BEGIN

	LI32 r31, VI

	//the frame : r10 = y , r11 = p , r12 = line ptr
	LI32 r12, FB_U
	li r10, 0
1:	li r11, 0
2:	slwi r13, r11, 1
	add r13, r13, r10	//y0
	addi r14, r13, 1	//y1
	xor r15, r11, r10	//u
	mulli r16, r10, 3
	add r16, r16, r11	//v
	rlwinm r13, r13, 24, 0, 7
	rlwimi r13, r15, 16, 8, 15
	rlwimi r13, r14, 8, 16, 23
	rlwimi r13, r16, 0, 24, 31
	slwi r17, r11, 2
	stwx r13, r12, r17
	addi r11, r11, 1
	cmpwi r11, 320
	blt 2b
	addi r12, r12, 1280
	addi r10, r10, 1
	cmpwi r10, 480
	blt 1b
	sync

	//spot checks of the frame : line 0 pair 0 , line 7 pair 100 (y0 207 , u 99 , y1 208 , v 121)
	LI32 r12, FB_U
	lwz r9, 0(r12)
	CHECK 1, r9, 0x00000100
	LI32 r12, FB_U + 7 * 1280 + 100 * 4
	lwz r9, 0(r12)
	CHECK 2, r9, 0xCF63D079

	//ntsc 480i , 640 wide , both fields from the frame
	W16 DCR, 2
	W16 VTR, 0x0F06
	W32 HTR0, 0x476901AD
	W32 VTO, 0x00030018
	W32 VTE, 0x00020019
	W16 VICLK, 0
	W32 TFBL, POFF | (FB >> 5)
	W32 BFBL, POFF | ((FB + 1280) >> 5)
	W16 HSW, (40 << 8) | 80
	W16 DCR, 1
	lwz r9, TFBL(r31)
	CHECK 3, r9, POFF | (FB >> 5)
	lhz r9, HSW(r31)
	CHECK 4, r9, (40 << 8) | 80
	//2 frames = both fields twice
	WAIT_LINE 1
	WAIT_LINE 1
	CHECK 5, r24, 1

	//240p , 320 fetched (wpl 20) , first 4 pixels skipped (xof 4) : 316 wide , 240 lines , one line apart
	W16 DCR, 2
	W32 VTO, 0x00040018
	W32 VTE, 0x00040018
	W32 TFBL, POFF | (4 << 24) | (FB >> 5)
	W16 HSW, (20 << 8) | 40
	W16 DCR, 5
	WAIT_LINE 1
	WAIT_LINE 1
	CHECK 6, r24, 1
	lwz r9, TFBL(r31)
	CHECK 7, r9, POFF | (4 << 24) | (FB >> 5)

	TEST_END
