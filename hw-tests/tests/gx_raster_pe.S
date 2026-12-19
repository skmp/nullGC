//gx raster + pixel engine , supervisor : rects drawn through the whole pipe (vertex color -> a pass through
//tev stage -> pe -> efb) , read back through the cpu efb aperture (color + z) :
//top left fill rule (edges through pixel centers , the quad's diagonal once) , scissor , scissor offset ,
//z lequal w/ and w/o update , early vs late z around a failing alpha test , blend src alpha / inv src alpha ,
//subtract (does nothing) , logic xor , rgba6 + dst alpha + the pe alpha read modes , linear fog
//no oracle (gc hardware) ; register layouts from public gx register descriptions (yagcd) , expected values
//worked out by hand : the blend (s * a + d * (1 - a) , cut) , subtract (measured on a
//wii : the bit does nothing) , fog (linear , ortho : the fraction is the window z) , early z updates z before the alpha test (sdk docs) ,
//the z peek word (measured on a wii : 0x3F800000 | z >> 1 , raw w/ pe 0x08 bit 2)
//ngc-no-oracle
//ngc-args: --gx-inline
#include "test.h"
#include "gx.h"
#include "tests/gx_raster.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE
	R_SETUP
	//black , z 0xFFFFFF (z always + update)
	GX_BP 0x40, 1 | (7 << 1) | (1 << 4)
	R_RECT 0.0, 0.0, 640.0, 528.0, -1.0, 0x000000FF
	GX_BP 0x40, 0
	R_DONE
	CHECK 1, r3, 1
	R_Z 2, 0, 0, 0xFFFFFF
	R_Z 3, 639, 527, 0xFFFFFF
	R_PIX 4, 320, 200, 0

	//fill rule : [10.5 , 20.5) x [5.5 , 15.5) , left/top edges in , right/bottom out ; added (one , one) so a
	//pixel on the quad's diagonal drawn by both triangles would read 0x808080
	GX_BP 0x41, 0x18 | 1 | (1 << 8) | (1 << 5)
	R_RECT 10.5, 5.5, 20.5, 15.5, -1.0, 0x404040FF
	GX_BP 0x41, 0x18
	R_DONE
	R_PIX 10, 10, 5, 0x404040
	R_PIX 11, 19, 14, 0x404040
	R_PIX 12, 12, 7, 0x404040
	R_PIX 13, 17, 8, 0x404040
	R_PIX 14, 10, 14, 0x404040
	R_PIX 15, 19, 5, 0x404040
	R_PIX 16, 20, 10, 0
	R_PIX 17, 15, 15, 0
	R_PIX 18, 9, 10, 0
	R_PIX 19, 15, 4, 0

	//scissor x 30-39 , y 20-29 : a bigger rect fills just the box
	GX_BP 0x20, (342 + 20) | ((342 + 30) << 12)
	GX_BP 0x21, (342 + 29) | ((342 + 39) << 12)
	R_RECT 25.0, 15.0, 50.0, 40.0, -1.0, 0xFF0000FF
	R_DONE
	R_PIX 20, 30, 20, 0xFF0000
	R_PIX 21, 39, 29, 0xFF0000
	R_PIX 22, 29, 25, 0
	R_PIX 23, 40, 25, 0
	R_PIX 24, 35, 19, 0
	R_PIX 25, 35, 30, 0
	//scissor offset x 10 , y 4 (regs (342 + off) / 2) : su (60 , 60) is efb (50 , 56) , the scissor box
	//(su 60-69) is compared before the offset
	GX_BP 0x20, (342 + 60) | ((342 + 60) << 12)
	GX_BP 0x21, (342 + 69) | ((342 + 69) << 12)
	GX_BP 0x59, ((342 + 10) / 2) | (((342 + 4) / 2) << 10)
	R_RECT 55.0, 55.0, 75.0, 75.0, -1.0, 0x00FF00FF
	GX_BP 0x59, 171 | (171 << 10)
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 527) | ((342 + 639) << 12)
	R_DONE
	R_PIX 26, 50, 56, 0x00FF00
	R_PIX 27, 59, 65, 0x00FF00
	R_PIX 28, 60, 60, 0
	R_PIX 29, 49, 60, 0
	R_PIX 30, 55, 55, 0

	//z lequal + update : red at 0x400000 , green behind it (0x800000) , blue in front (0x200000)
	GX_BP 0x40, 1 | (3 << 1) | (1 << 4)
	R_RECT 100.0, 100.0, 140.0, 140.0, -12582912.0, 0xFF0000FF
	R_RECT 120.0, 120.0, 160.0, 160.0, -8388608.0, 0x00FF00FF
	R_RECT 130.0, 90.0, 150.0, 130.0, -14680064.0, 0x0000FFFF
	R_DONE
	R_PIX 31, 110, 110, 0xFF0000
	R_PIX 32, 125, 125, 0xFF0000
	R_PIX 33, 150, 150, 0x00FF00
	R_PIX 34, 135, 125, 0x0000FF
	R_PIX 35, 145, 135, 0x00FF00
	R_Z 36, 135, 125, 0x200001
	R_Z 37, 150, 150, 0x800000
	R_Z 38, 110, 110, 0x400001
	//update off : the color goes in , z stays
	GX_BP 0x40, 1 | (3 << 1)
	R_RECT 100.0, 100.0, 104.0, 104.0, -15728640.0, 0xFFFF00FF
	//greater : 0x300000 > 0x400000 fails
	GX_BP 0x40, 1 | (4 << 1) | (1 << 4)
	R_RECT 104.0, 100.0, 108.0, 104.0, -13631488.0, 0xFFFFFFFF
	GX_BP 0x40, 0
	R_DONE
	R_PIX 39, 101, 101, 0xFFFF00
	R_Z 40, 101, 101, 0x400001
	R_PIX 41, 105, 101, 0xFF0000

	//alpha test a > 128 (and always) kills the a = 0 rect ; z less + update , z 0x100000 :
	//late z (pe ctrl bit 6 clear) leaves z , early z (bit 6) wrote it before the test
	GX_BP 0xF3, 128 | (4 << 16) | (7 << 19)
	GX_BP 0x40, 1 | (1 << 1) | (1 << 4)
	R_RECT 200.0, 100.0, 210.0, 110.0, -15728640.0, 0xFFFFFF00
	GX_BP 0x43, 1 << 6
	R_RECT 210.0, 100.0, 220.0, 110.0, -15728640.0, 0xFFFFFF00
	GX_BP 0x43, 0
	GX_BP 0xF3, 0x3F0000
	GX_BP 0x40, 0
	R_DONE
	R_PIX 42, 205, 105, 0
	R_Z 43, 205, 105, 0xFFFFFF
	R_PIX 44, 215, 105, 0
	R_Z 45, 215, 105, 0x100001
	//the z word as the cpu gets it w/ pe 0x08 bit 2 clear
	R_ZF 56, 215, 105, 0x3F880000
	R_ZF 57, 205, 105, 0x3FFFFFFF

	//blend over (100 150 200) : (200 100 50 a 64) src alpha / inv src alpha -> 125 137 162 (200/4 + 300/4 ,
	//25 + 112.5 , 12.5 + 150 cut) , subtract w/ factors one one -> the sum 255 250 250 , logic xor -> 172 242 250
	R_RECT 300.0, 100.0, 330.0, 110.0, -1.0, 0x6496C8FF
	GX_BP 0x41, 0x18 | 1 | (4 << 8) | (5 << 5)
	R_RECT 300.0, 100.0, 310.0, 110.0, -1.0, 0xC8643240
	GX_BP 0x41, 0x18 | 1 | (1 << 11) | (1 << 8) | (1 << 5)
	R_RECT 310.0, 100.0, 320.0, 110.0, -1.0, 0xC8643240
	GX_BP 0x41, 0x18 | 2 | (6 << 12)
	R_RECT 320.0, 100.0, 330.0, 110.0, -1.0, 0xC8643240
	GX_BP 0x41, 0x18
	R_DONE
	R_PIX 46, 305, 105, 0x7D89A2
	R_PIX 47, 315, 105, 0xFFFAFA
	R_PIX 48, 325, 105, 0xACF2FA

	//rgba6_z24 , dst alpha 0xC0 : a 48 (6 bit) , r 63 , g 32 , b 0 ; peeks widen 6 -> 8 bits by bit
	//replication (0xC3 0xFF 0x82 0x00) , the alpha byte per the pe alpha read mode
	GX_BP 0x43, 1
	GX_BP 0x42, (1 << 8) | 0xC0
	R_RECT 400.0, 100.0, 410.0, 110.0, -1.0, 0xFF800040
	GX_BP 0x42, 0
	R_DONE
	R_ALPHA_READ 2
	R_PIXA 49, 405, 105, 0xC3FF8200
	R_ALPHA_READ 1
	R_PIXA 50, 405, 105, 0xFFFF8200
	R_ALPHA_READ 0
	R_PIXA 51, 405, 105, 0x00FF8200
	GX_BP 0x43, 0

	//linear fog , orthographic : a = 1.0 (0x3F800 , the top of the single) , c = 0 , shift 0 : the fog fraction
	//is z / 2^24 = 0.5 at 0x800000 , F 128 is used as 129 / 256 , black + fog color (200 100 0) -> 101 50 0
	GX_BP 0xEE, 0x3F800
	GX_BP 0xEF, 0
	GX_BP 0xF0, 0
	GX_BP 0xF2, 0xC86400
	GX_BP 0xF1, (1 << 20) | (2 << 21)
	R_RECT 500.0, 100.0, 510.0, 110.0, -8388608.0, 0x000000FF
	GX_BP 0xF1, 0
	R_DONE
	R_PIX 52, 505, 105, 0x653200

	TEST_END
