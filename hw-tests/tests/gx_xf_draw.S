//gx xf : geometry through the whole pipe , checked by efb peeks (0xC8000000)
//ortho/viewport mapping (efb x = 320 ndc_x + 320 + viewport x , y = 240 - 240 ndc_y , pixel centers at +0.5) ,
//culling (bp gen mode 14-15 : 1 back , 2 front , 3 all ; front = clockwise on screen) , the pos matrix index
//(vertex byte w/ the vcd bit , else the xf matrix index reg) , near/far clipping of a perspective triangle ,
//a 4 pixel line , a 2 pixel point (1/6 pixel units) , a strip and a fan
//no oracle (gc hardware) , expected pixels from the public xf/bp register descriptions (yagcd) and the gx
//transform math worked by hand (see each scene) ; scenes use flat colors and edges away from pixel centers
//ngc-no-oracle
#include "test.h"
#include "gx.h"
#include "tests/gx_xf.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000

	//vertex w/ a pos/nrm matrix index byte (XF_FMT_PC 1)
	.macro XF_VI idx, x, y, z, rgba
	GX_U8 \idx
	XF_V \x, \y, \z, \rgba
	.endm

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE
	XF_PIPE
	XF_BASE
	XF_VIEWPORT 662.0
	XF_ORTHO
	XF_FMT_PC 0
	XF_CLEAR
	CHECK 1, r3, 1

	//flat quad ndc x -1..-0.5 , y 0.5..1 : efb [0 , 160) x [0 , 120)
	XF_QUAD -1.0, 0.5, -0.5, 1.0, 0.0, 0xFF0000FF
	XF_DONE
	XF_PIX 2, 80, 60, 0xFF0000
	XF_PIX 3, 0, 0, 0xFF0000
	XF_PIX 4, 159, 119, 0xFF0000
	XF_PIX 5, 160, 60, 0
	XF_PIX 6, 80, 120, 0

	//cull back : the clockwise quad (green , efb x 160-319) stays , the counter clockwise one (blue , 320-479) goes
	GX_BP 0x00, (1 << 4) | (1 << 14)
	XF_QUAD -0.5, 0.5, 0.0, 1.0, 0.0, 0x00FF00FF
	GX_DRAW GX_QUADS, 0, 4
	XF_V 0.0, 1.0, 0.0, 0x0000FFFF
	XF_V 0.0, 0.5, 0.0, 0x0000FFFF
	XF_V 0.5, 0.5, 0.0, 0x0000FFFF
	XF_V 0.5, 1.0, 0.0, 0x0000FFFF
	//cull front , efb y 120-239 : the other way round
	GX_BP 0x00, (1 << 4) | (2 << 14)
	XF_QUAD -0.5, 0.0, 0.0, 0.5, 0.0, 0x00FF00FF
	GX_DRAW GX_QUADS, 0, 4
	XF_V 0.0, 0.5, 0.0, 0x0000FFFF
	XF_V 0.0, 0.0, 0.0, 0x0000FFFF
	XF_V 0.5, 0.0, 0.0, 0x0000FFFF
	XF_V 0.5, 0.5, 0.0, 0x0000FFFF
	//cull all , efb x 480-639 y 0-119 : nothing
	GX_BP 0x00, (1 << 4) | (3 << 14)
	XF_QUAD 0.5, 0.5, 1.0, 1.0, 0.0, 0xFFFFFFFF
	XF_DONE
	XF_PIX 7, 240, 60, 0x00FF00
	XF_PIX 8, 400, 60, 0
	XF_PIX 9, 240, 180, 0
	XF_PIX 10, 400, 180, 0x0000FF
	XF_PIX 11, 560, 60, 0
	GX_BP 0x00, (1 << 4)

	//pos matrix index : vertex index 3 (translate x +0.5 ndc = +160 px) w/ the vcd bit ,
	//xf matrix index reg 6 (translate y -0.5 = +120 px) w/o
	XF_MTX_T 3, 0.5, 0.0, 0.0
	XF_MTX_T 6, 0.0, -0.5, 0.0
	XF_FMT_PC 1
	GX_XF 0x1018, 6
	GX_DRAW GX_QUADS, 0, 4
	XF_VI 3, -1.0, 0.5, 0.0, 0xFFFF00FF
	XF_VI 3, -0.5, 0.5, 0.0, 0xFFFF00FF
	XF_VI 3, -0.5, 0.0, 0.0, 0xFFFF00FF
	XF_VI 3, -1.0, 0.0, 0.0, 0xFFFF00FF
	XF_FMT_PC 0
	XF_QUAD -1.0, 0.0, -0.5, 0.5, 0.0, 0x00FFFFFF
	XF_DONE
	XF_PIX 12, 240, 180, 0xFFFF00
	XF_PIX 13, 80, 180, 0
	XF_PIX 14, 80, 300, 0x00FFFF
	GX_XF 0x1018, 0
	XF_CLEAR

	//perspective near 1 far 3 : a (-1 -1 -2) b (1 -1 -2) at ndc y -0.5 , c (0 1 -0.5) is in front of the near
	//plane : edges a-c / b-c cut at z -1 , 2/3 of the way : (-+1/3 1/3 -1) , ndc y 1/3 ; the visible trapezoid
	//spans efb y 160-360 (unclipped , c would land at ndc y 2)
	XF_PERSP
	GX_DRAW GX_TRIS, 0, 3
	XF_V -1.0, -1.0, -2.0, 0xFFFFFFFF
	XF_V 1.0, -1.0, -2.0, 0xFFFFFFFF
	XF_V 0.0, 1.0, -0.5, 0xFFFFFFFF
	XF_DONE
	XF_PIX 15, 320, 180, 0xFFFFFF
	XF_PIX 16, 320, 132, 0
	XF_PIX 17, 320, 355, 0xFFFFFF
	XF_PIX 18, 320, 362, 0
	XF_ORTHO
	XF_CLEAR
	//far : c (0 1 -4) is behind the far plane (z -3) , cut halfway : ndc y 0 (efb y 240) , unclipped ndc y 0.25
	XF_PERSP
	GX_DRAW GX_TRIS, 0, 3
	XF_V -1.0, -1.0, -2.0, 0xFFFFFFFF
	XF_V 1.0, -1.0, -2.0, 0xFFFFFFFF
	XF_V 0.0, 1.0, -4.0, 0xFFFFFFFF
	XF_DONE
	XF_PIX 19, 320, 250, 0xFFFFFF
	XF_PIX 20, 320, 230, 0
	XF_ORTHO
	XF_CLEAR

	//line , 24/6 = 4 pixels wide , x major so widened in y : ndc y -0.5 (efb 360) -> rows 358-361 , x 160-479 ;
	//cull all doesn't touch lines
	GX_BP 0x00, (1 << 4) | (3 << 14)
	GX_BP 0x22, 24
	GX_DRAW GX_LINES, 0, 2
	XF_V -0.5, -0.5, 0.0, 0xFFFFFFFF
	XF_V 0.5, -0.5, 0.0, 0xFFFFFFFF
	//point , 12/6 = 2 pixels at ndc (0.5 0.5) = efb (480 120) : pixels 479-480 x 119-120
	GX_BP 0x22, 12 << 8
	GX_DRAW GX_POINTS, 0, 1
	XF_V 0.5, 0.5, 0.0, 0xFFFFFFFF
	XF_DONE
	XF_PIX 21, 320, 358, 0xFFFFFF
	XF_PIX 22, 320, 361, 0xFFFFFF
	XF_PIX 23, 320, 357, 0
	XF_PIX 24, 320, 362, 0
	XF_PIX 25, 160, 360, 0xFFFFFF
	XF_PIX 26, 159, 360, 0
	XF_PIX 27, 479, 360, 0xFFFFFF
	XF_PIX 28, 480, 360, 0
	XF_PIX 29, 480, 120, 0xFFFFFF
	XF_PIX 30, 479, 119, 0xFFFFFF
	XF_PIX 31, 481, 120, 0
	XF_PIX 32, 480, 121, 0
	XF_PIX 33, 478, 119, 0
	XF_PIX 34, 479, 118, 0
	GX_BP 0x00, (1 << 4)
	GX_BP 0x22, 0
	XF_CLEAR

	//viewport x origin 100 : the first quad moves to efb x 100-259
	XF_VIEWPORT 762.0
	XF_QUAD -1.0, 0.5, -0.5, 1.0, 0.0, 0xFFFFFFFF
	XF_DONE
	XF_PIX 35, 99, 60, 0
	XF_PIX 36, 100, 60, 0xFFFFFF
	XF_PIX 37, 259, 60, 0xFFFFFF
	XF_PIX 38, 260, 60, 0
	XF_VIEWPORT 662.0
	XF_CLEAR

	//strip tl bl tr br : efb [0 , 160) x [360 , 480) ; fan around a corner : [480 , 640) x [360 , 480)
	GX_DRAW GX_STRIP, 0, 4
	XF_V -1.0, -0.5, 0.0, 0xFF00FFFF
	XF_V -1.0, -1.0, 0.0, 0xFF00FFFF
	XF_V -0.5, -0.5, 0.0, 0xFF00FFFF
	XF_V -0.5, -1.0, 0.0, 0xFF00FFFF
	GX_DRAW GX_FAN, 0, 4
	XF_V 0.5, -0.5, 0.0, 0x808080FF
	XF_V 1.0, -0.5, 0.0, 0x808080FF
	XF_V 1.0, -1.0, 0.0, 0x808080FF
	XF_V 0.5, -1.0, 0.0, 0x808080FF
	XF_DONE
	XF_PIX 39, 80, 420, 0xFF00FF
	XF_PIX 40, 0, 360, 0xFF00FF
	XF_PIX 41, 159, 479, 0xFF00FF
	XF_PIX 42, 160, 420, 0
	XF_PIX 43, 560, 420, 0x808080
	XF_PIX 44, 480, 479, 0x808080
	XF_PIX 45, 639, 360, 0x808080
	XF_PIX 46, 479, 420, 0
	TEST_END
