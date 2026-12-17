//gx efb -> xfb copies , supervisor : rows of known colors drawn through the pipe , copied to the xfb in
//ram (bp 0x49-0x52 , to xfb) and read back as yuyv words (uncached) : white , black , red , red/blue pairs
//(the pair shares u/v) , the 2x y scale (bp 0x4E = 128 , the odd lines half way) , clear on copy
//(clear color + z , z update set) , nothing past the copied lines
//no oracle (gc hardware) ; register layouts from public gx copy register descriptions (yagcd) , expected
//values : bt.601 studio range rgb -> ycbcr (white 235/128/128 , black 16/128/128 , red 82/90/240 , blue
//41/240/110) ; u v (left + 2 even + odd) >> 2 , left the even pixel again for the first pair , the y scale lerps the
//bytes : as measured on a wii , see sw/sw_copy.cpp
//gx_copy_xfb_inline.S runs the same body w/ --gx-inline , this one w/ the threaded consumer
//ngc-no-oracle
#include "test.h"
#include "gx.h"
#include "tests/gx_raster.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define XFB 0x00500000
#define XFB2 0x00510000

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE
	R_SETUP
	//16 wide : white , black , red , red w/ blue at odd x
	R_RECT 0.0, 0.0, 16.0, 1.0, -1.0, 0xFFFFFFFF
	R_RECT 0.0, 1.0, 16.0, 2.0, -1.0, 0x000000FF
	R_RECT 0.0, 2.0, 16.0, 4.0, -1.0, 0xFF0000FF
	R_RECT 1.0, 3.0, 2.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 3.0, 3.0, 4.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 5.0, 3.0, 6.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 7.0, 3.0, 8.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 9.0, 3.0, 10.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 11.0, 3.0, 12.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 13.0, 3.0, 14.0, 4.0, -1.0, 0x0000FFFF
	R_RECT 15.0, 3.0, 16.0, 4.0, -1.0, 0x0000FFFF
	R_DONE
	CHECK 1, r3, 1
	R_PIX 2, 1, 3, 0x0000FF
	R_PIX 3, 2, 3, 0xFF0000

	//16x4 , 32 byte lines
	GX_EFB_COPY 0, 0, 16, 4, XFB, 32, (1 << 14)
	R_DONE
	R_RAM32 10, XFB, 0xEB80EB80
	R_RAM32 11, XFB + 28, 0xEB80EB80
	R_RAM32 12, XFB + 32, 0x10801080
	R_RAM32 13, XFB + 64, 0x525A52F0
	//u (3 * 90 + 240) >> 2 , v (3 * 240 + 110) >> 2 , the other pairs (2 * 90 + 2 * 240) >> 2 , (2 * 240 + 2 * 110) >> 2
	R_RAM32 14, XFB + 96, 0x527F29CF
	R_RAM32 15, XFB + 124, 0x52A529AF
	R_RAM32 16, XFB + 128, 0

	//y scale 256/128 : 7 lines , 0 0.5 1 1.5 2 2.5 3 , (a + b + 1) >> 1 there
	GX_BP 0x4E, 128
	GX_EFB_COPY 0, 0, 16, 4, XFB2, 32, (1 << 14) | (1 << 10)
	R_DONE
	R_RAM32 20, XFB2 + 0 * 32, 0xEB80EB80
	R_RAM32 21, XFB2 + 1 * 32, 0x7E807E80
	R_RAM32 22, XFB2 + 2 * 32, 0x10801080
	R_RAM32 23, XFB2 + 3 * 32, 0x316D31B8
	R_RAM32 24, XFB2 + 4 * 32, 0x525A52F0
	R_RAM32 25, XFB2 + 6 * 32, 0x527F29CF
	R_RAM32 26, XFB2 + 7 * 32, 0

	//clear on copy : color (a r / g b) 0x40 0x11 / 0x22 0x33 , z 0x654321 (z update on) , the rect only
	GX_BP 0x4F, 0x4011
	GX_BP 0x50, 0x2233
	GX_BP 0x51, 0x654321
	GX_BP 0x40, 1 | (7 << 1) | (1 << 4)
	GX_EFB_COPY 0, 0, 16, 4, XFB, 32, (1 << 14) | (1 << 11)
	GX_BP 0x40, 0
	R_DONE
	R_RAM32 30, XFB + 64, 0x525A52F0
	R_PIX 31, 0, 0, 0x112233
	R_PIX 32, 15, 3, 0x112233
	R_Z 33, 7, 2, 0x654321
	R_PIX 34, 16, 0, 0
	R_Z 35, 16, 0, 0

	TEST_END
