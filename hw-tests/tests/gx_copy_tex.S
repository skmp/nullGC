//gx efb -> texture copies , supervisor : an 8x8 efb area in 4 quadrants (red , green / blue , white) drawn
//through the pipe at z 0x123457 , copied to ram (bp 0x52 , texture) and read back (uncached) in the gx
//texture block layouts : rgba8 (4x4 , a r then g b) , rgb565 , rgb5a3 , i8 (intensity) , ia8 (intensity) ,
//the 2x box downscale , z copies (pe format z24) as z24x8 , z16 , z8m
//no oracle (gc hardware) ; texture formats + tiling from public gx texture descriptions (yagcd) , the copy
//control bits from the public copy register description , intensity = bt.601 studio range y (red 82 ,
//green 144 , blue 41 , white 235)
//ngc-no-oracle
//ngc-args: --gx-inline
#include "test.h"
#include "gx.h"
#include "tests/gx_raster.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define TEX 0x00600000

//copy control for texture format tf , + intensity , 2x box
#define TF(tf) ((((tf) & 7) << 4) | (((tf) >> 3) << 3))
#define INT (1 << 15)
#define HALF (1 << 9)

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE
	R_SETUP
	//z always + update , vertex z 0x123456 - 2^24 -> z 0x123457 (gx_raster.inc)
	GX_BP 0x40, 1 | (7 << 1) | (1 << 4)
	R_RECT 0.0, 0.0, 4.0, 4.0, -15584170.0, 0xFF0000FF
	R_RECT 4.0, 0.0, 8.0, 4.0, -15584170.0, 0x00FF00FF
	R_RECT 0.0, 4.0, 4.0, 8.0, -15584170.0, 0x0000FFFF
	R_RECT 4.0, 4.0, 8.0, 8.0, -15584170.0, 0xFFFFFFFF
	GX_BP 0x40, 0
	R_DONE
	CHECK 1, r3, 1
	R_Z 2, 7, 7, 0x123457

	//rgba8 : 2 blocks a row (128 bytes) , block = 16 a r pairs then 16 g b pairs
	GX_EFB_COPY 0, 0, 8, 8, TEX, 128, TF(6)
	R_DONE
	R_RAM16 10, TEX, 0xFFFF
	R_RAM16 11, TEX + 32, 0x0000
	R_RAM16 12, TEX + 64 + 30, 0xFF00
	R_RAM16 13, TEX + 64 + 32 + 30, 0xFF00
	R_RAM16 14, TEX + 128, 0xFF00
	R_RAM16 15, TEX + 128 + 32, 0x00FF
	R_RAM16 16, TEX + 192 + 10, 0xFFFF
	R_RAM16 17, TEX + 192 + 32 + 10, 0xFFFF

	//rgb565 , 4x4 blocks of 32 bytes
	GX_EFB_COPY 0, 0, 8, 8, TEX, 64, TF(4)
	R_DONE
	R_RAM16 20, TEX, 0xF800
	R_RAM16 21, TEX + 32, 0x07E0
	R_RAM16 22, TEX + 64, 0x001F
	R_RAM16 23, TEX + 96 + 30, 0xFFFF
	//rgb5a3 , opaque : 1 r5 g5 b5
	GX_EFB_COPY 0, 0, 8, 8, TEX, 64, TF(5)
	R_DONE
	R_RAM16 24, TEX, 0xFC00
	R_RAM16 25, TEX + 64, 0x801F

	//i8 w/ intensity : 8x4 blocks , one a row (32 bytes)
	GX_EFB_COPY 0, 0, 8, 8, TEX, 32, TF(1) | INT
	R_DONE
	R_RAM8 30, TEX, 82
	R_RAM8 31, TEX + 4, 144
	R_RAM8 32, TEX + 32, 41
	R_RAM8 33, TEX + 32 + 31, 235
	//ia8 w/ intensity : a , y
	GX_EFB_COPY 0, 0, 8, 8, TEX, 64, TF(3) | INT
	R_DONE
	R_RAM16 34, TEX + 96, 0xFFEB

	//2x box : 4x4 out , one rgba8 block ; (0 , 0) from red , (2 , 0) green , (3 , 3) white ; past it the ia8
	//copy (blue , a 0xFF y 41)
	GX_EFB_COPY 0, 0, 8, 8, TEX, 64, TF(6) | HALF
	R_DONE
	R_RAM16 40, TEX, 0xFFFF
	R_RAM16 41, TEX + 32, 0x0000
	R_RAM16 42, TEX + 4, 0xFF00
	R_RAM16 43, TEX + 32 + 4, 0xFF00
	R_RAM16 44, TEX + 30, 0xFFFF
	R_RAM16 45, TEX + 62, 0xFFFF
	R_RAM16 46, TEX + 64, 0xFF29

	//z (pe format z24 , as the sdk sets it around a z copy) : z24x8 (a = 0xFF , then z bytes) , z16 (top
	//16 bits) , z8m (bits 8-15)
	GX_BP 0x43, 3
	GX_EFB_COPY 0, 0, 8, 8, TEX, 128, TF(6)
	R_DONE
	R_RAM16 50, TEX, 0xFF12
	R_RAM16 51, TEX + 32, 0x3457
	GX_EFB_COPY 0, 0, 8, 8, TEX, 64, TF(3)
	R_DONE
	R_RAM16 52, TEX, 0x1234
	GX_EFB_COPY 0, 0, 8, 8, TEX, 32, TF(9)
	R_DONE
	R_RAM8 53, TEX + 5, 0x34
	GX_BP 0x43, 0

	TEST_END
