//gx sw renderer determinism , supervisor : a perspective scene (gradient background , a gouraud floor w/
//perspective fog , a gouraud triangle , a translucent box blended over it , z lequal) copied to a 640x480
//xfb and shown as ntsc 480i , the fields' crc32s (--frame-crc) must match on every host , threaded
//(this file : the field they show up in depends on how fast the gx thread is , so any field) and inline
//(gx_raster_crc_inline.S : fields 1 and 2)
//no oracle (gc hardware) ; the crcs are nullGC's own output (a determinism check , not a hw reference) ,
//the self checks : the background's corner colors
//register layouts from public gx/vi register descriptions (yagcd) , the fog parameters the sdk way for
//near 1 far 3 fog 1..3 : a 0.75 / 2^2 , b 1.5 = 0.75 * 2^1 (mantissa 0.75 * 2^23 , shift 2) , c 0.5
//re-pinned in phase 5 (integer per pixel model , gx/setup/setup.h) : 1421 background pixels whose red is
//exactly n + 0.5 now round up (the f64 barycentrics had them at n + 0.4999..) , and the fog factor is exact
//integer math instead of a rounded single (1 step off for 124 of the 2^24 z values w/ these parameters)
//re-pinned for the wii's rasterizer rules , then its fog , blend and xfb copy (docs/hw/GX_RASTER.md , the crcs are still
//our output)
//ngc-no-oracle
//ngc-args: --frame-crc
//ngc-expect-stdout: vi: field [0-9]+ crc 0x90C1445F
//ngc-expect-stdout: vi: field [0-9]+ crc 0xA85F488A
#include "test.h"
#include "gx.h"
#include "tests/gx_raster.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define XFB 0x00500000
#define VI 0xCC002000
#define POFF 0x10000000

	.macro W32 off, val
	LI32 r9, \val
	stw r9, \off(r31)
	.endm
	.macro W16 off, val
	li r9, \val
	sth r9, \off(r31)
	.endm

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE
	R_SETUP
	//perspective : x' = x , y' = y , z' = -0.5 z - 1.5 , w' = -z (near 1 , far 3) ; viewport 640x480 , y up
	GX_XF_N 0x101A, 6
	GX_F32 320.0
	GX_F32 -240.0
	GX_F32 16777215.0
	GX_F32 662.0
	GX_F32 582.0
	GX_F32 16777215.0
	GX_XF_N 0x1020, 7
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -0.5
	GX_F32 -1.5
	GX_U32 0

	//background at z -2.9 , blue at the top , black at the bottom , z always + update
	GX_BP 0x40, 1 | (7 << 1) | (1 << 4)
	GX_DRAW GX_QUADS, 0, 4
	R_V -2.9, 2.9, -2.9, 0x2040FFFF
	R_V 2.9, 2.9, -2.9, 0x2040FFFF
	R_V 2.9, -2.9, -2.9, 0x000000FF
	R_V -2.9, -2.9, -2.9, 0x000000FF
	//z lequal + update
	GX_BP 0x40, 1 | (3 << 1) | (1 << 4)
	//floor , perspective fog toward grey
	GX_BP 0xEE, 0x3E400
	GX_BP 0xEF, 0x600000
	GX_BP 0xF0, 2
	GX_BP 0xF2, 0x808080
	GX_BP 0xF1, 0x3F000 | (2 << 21)
	GX_DRAW GX_QUADS, 0, 4
	R_V -1.2, -0.8, -1.6, 0xFF0000FF
	R_V 1.2, -0.8, -1.6, 0x00FF00FF
	R_V 1.2, -0.8, -2.8, 0x0000FFFF
	R_V -1.2, -0.8, -2.8, 0xFFFFFFFF
	GX_BP 0xF1, 0
	//gouraud triangle
	GX_DRAW GX_TRIS, 0, 3
	R_V -0.9, 0.9, -2.0, 0xFF2020FF
	R_V 0.0, 0.2, -1.2, 0x20FF20FF
	R_V 0.9, 0.85, -2.5, 0x2020FFFF
	//translucent box , src alpha / inv src alpha , z lequal w/o update
	GX_BP 0x40, 1 | (3 << 1)
	GX_BP 0x41, 0x18 | 1 | (4 << 8) | (5 << 5)
	GX_DRAW GX_QUADS, 0, 4
	R_V -0.5, 0.6, -1.5, 0xFFFF0080
	R_V 0.5, 0.6, -1.5, 0xFFFF0080
	R_V 0.5, -0.2, -1.5, 0xFFFF0080
	R_V -0.5, -0.2, -1.5, 0xFFFF0080
	GX_BP 0x41, 0x18
	GX_BP 0x40, 0
	R_DONE
	CHECK 1, r3, 1
	//the background's top/bottom lines : half a pixel (1/960) from the vertex colors , floored
	R_PIX 2, 0, 0, 0x1F3FFE
	R_PIX 3, 639, 479, 0

	//640x480 -> xfb , 1280 byte lines
	GX_EFB_COPY 0, 0, 640, 480, XFB, 1280, (1 << 14)
	R_DONE
	CHECK 4, r3, 1

	//ntsc 480i from the xfb (as vi_xfb.S)
	LI32 r31, VI
	W16 0x02, 2
	W16 0x00, 0x0F06
	W32 0x04, 0x476901AD
	W32 0x0C, 0x00030018
	W32 0x10, 0x00020019
	W16 0x6C, 0
	W32 0x1C, POFF | (XFB >> 5)
	W32 0x24, POFF | ((XFB + 1280) >> 5)
	W16 0x48, (40 << 8) | 80
	W16 0x02, 1
	//a couple of frames
	LI32 r25, 0x01000000
	mtctr r25
1:	lhz r24, 0x2C(r31)
	cmpwi r24, 1
	bne 2f
	bdnz 1b
2:	lhz r24, 0x2C(r31)
	cmpwi r24, 1
	beq 3f
	bdnz 2b
3:
	TEST_END
