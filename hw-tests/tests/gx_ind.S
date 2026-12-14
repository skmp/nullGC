//gx indirect texturing , supervisor : 16x16 rects , each samples one texel of an 8x4 i8 texture (texel (x , y)
//= x << 4 | y , nearest , clamp) at a constant texcoord moved by the indirect unit , read back through the cpu
//efb aperture : no offset , a static matrix on s , one on u -> t , a negative entry , the s wrap (16) , add prev
//over 2 stages , bump alpha (ras = the top bits of the indirect texel) plain and normalized
//the indirect texture is an i8 texture of 0x82 (s = t = u = 0x82 : 2 w/ the 8 bit bias of -128)
//no oracle (gc hardware) ; register layouts from public gx register descriptions (yagcd) , expected values
//worked out by hand : matrix entries s1.10 (512 = 0.5) , scale 2^(e - 17) , e = 18 -> offsets in whole texels ,
//coordinates at texel x.25 so the nearest texel doesn't depend on rounding
//ngc-no-oracle
//ngc-args: --gx-inline
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define TEX 0x00410000
#define ITEX 0x00410020
#define VCOL 0x10203040
#define CACHE_EVEN ((0x00000 >> 5) | (3 << 15) | (3 << 18))
#define CACHE_ODD ((0x80000 >> 5) | (3 << 15) | (3 << 18))

	.set RASC, 10
	.set TEXC, 8
	.set ZERO, 15

	.macro CENV s, a, b, c, d
	GX_BP 0xC0 + (\s) * 2, (\d) | ((\c) << 4) | ((\b) << 8) | ((\a) << 12) | (1 << 19)
	.endm
	//alpha = 0 (unused)
	.macro AENV s
	GX_BP 0xC1 + (\s) * 2, (7 << 4) | (7 << 7) | (7 << 10) | (7 << 13) | (1 << 19)
	.endm
	//2 texgens , 1 color , n stages , 1 indirect stage
	.macro STAGES n
	GX_BP 0x00, 2 | (1 << 4) | (((\n) - 1) << 10) | (1 << 16)
	.endm
	//tev order of stages 0/1 : texmap , texcoord , enable , color channel
	.macro ORDER m0, c0, e0, ch0, m1=0, c1=0, e1=0, ch1=0
	GX_BP 0x28, (\m0) | ((\c0) << 3) | ((\e0) << 6) | ((\ch0) << 7) | (((\m1) | ((\c1) << 3) | ((\e1) << 6) | ((\ch1) << 7)) << 12)
	.endm
	//indirect matrix m : rows (a b c) (d e f) s1.10 , scale e
	.macro IMTX m, a, b, c, d, e, f, s
	GX_BP 0x06 + (\m) * 3, ((\a) & 0x7FF) | (((\d) & 0x7FF) << 11) | (((\s) & 3) << 22)
	GX_BP 0x07 + (\m) * 3, ((\b) & 0x7FF) | (((\e) & 0x7FF) << 11) | ((((\s) >> 2) & 3) << 22)
	GX_BP 0x08 + (\m) * 3, ((\c) & 0x7FF) | (((\f) & 0x7FF) << 11) | ((((\s) >> 4) & 3) << 22)
	.endm
	//indirect setup of tev stage s : ind stage , format , bias (s t u bits) , bump alpha sel , matrix id ,
	//s/t wrap , add prev
	.macro ICMD s, bt, fmt, bias, bs, mid, sw, tw, ap
	GX_BP 0x10 + (\s), (\bt) | ((\fmt) << 2) | ((\bias) << 4) | ((\bs) << 7) | ((\mid) << 9) | ((\sw) << 13) | ((\tw) << 16) | ((\ap) << 20)
	.endm

	//texcoord 0 (s , t) in texels (/8 , /4 as floats) , texcoord 1 0
	.macro VTX x, y, s, t
	GX_F32 \x
	GX_F32 \y
	GX_F32 0.0
	GX_U32 VCOL
	GX_F32 \s
	GX_F32 \t
	GX_F32 0.0
	GX_F32 0.0
	.endm
	.macro RECT x, x1, s, t
	GX_DRAW GX_QUADS, 0, 4
	VTX \x, 0.0, \s, \t
	VTX \x1, 0.0, \s, \t
	VTX \x1, 16.0, \s, \t
	VTX \x, 16.0, \s, \t
	.endm

	.macro PEEK id, x, y, val
	LI32 r9, GX_EFB + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	clrlwi r9, r9, 8
	CHECK \id, r9, \val
	.endm

	TEST_BEGIN
	T_EE_OFF
	//textures through uncached stores : texel (x , y) of the 8x4 i8 block at byte y * 8 + x
	LI32 r10, 0xC0000000 | TEX
	li r11, 0
1:	andi. r12, r11, 7
	slwi r12, r12, 4
	srwi r13, r11, 3
	or r12, r12, r13
	stbx r12, r10, r11
	addi r11, r11, 1
	cmpwi r11, 32
	blt 1b
	LI32 r10, 0xC0000000 | ITEX
	li r11, 0
	li r12, 0x82
2:	stbx r12, r10, r11
	addi r11, r11, 1
	cmpwi r11, 32
	blt 2b

	GX_FIFO_INIT FIFO, FIFO_SIZE

	//vertex : pos xyz f32 , color0 rgba8 , tex0/1 st f32 , direct
	GX_CP 0x50, (1 << 9) | (1 << 13)
	GX_CP 0x60, 1 | (1 << 2)
	GX_CP 0x70, 1 | (4 << 1) | (1 << 13) | (5 << 14) | (1 << 21) | (4 << 22)
	GX_CP 0x80, 1 | (4 << 1)
	GX_CP 0x30, 0
	//xf : identity matrix 0 (positions and both texcoords) , vertex color , texgen 0/1 from tex0/1
	GX_XF_N 0x000, 12
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_XF 0x1018, 0
	GX_XF 0x1008, 1 | (2 << 4)
	GX_XF 0x1009, 1
	GX_XF 0x100E, 1
	GX_XF 0x1010, 1
	GX_XF 0x1012, 0
	GX_XF 0x103F, 2
	GX_XF 0x1040, 5 << 7
	GX_XF 0x1041, 6 << 7
	GX_XF 0x1050, 0
	GX_XF 0x1051, 0
	GX_XF_N 0x101A, 6
	GX_F32 320.0
	GX_F32 -240.0
	GX_F32 16777215.0
	GX_F32 662.0
	GX_F32 582.0
	GX_F32 16777215.0
	GX_XF_N 0x1020, 7
	GX_F32 0.003125
	GX_F32 -1.0
	GX_F32 -0.004166666666
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -0.5
	GX_U32 1
	//bp : scissor 640x480 , z off , color update , rgb8_z24 , both field lines , identity swap tables ,
	//alpha test always
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 479) | ((342 + 639) << 12)
	GX_BP 0x59, 171 | (171 << 10)
	GX_BP 0x40, 0
	GX_BP 0x41, 0x18
	GX_BP 0x43, 0
	GX_BP 0x44, 3
	GX_BP 0xF6, 0x4
	GX_BP 0xF7, 0xE
	GX_BP 0xF3, (7 << 16) | (7 << 19)
	//map 0 : the 8x4 i8 texture , map 1 : the indirect one , both nearest + clamp , texcoords 0/1 8x4 texels
	GX_BP 0x80, 0
	GX_BP 0x84, 0
	GX_BP 0x88, 7 | (3 << 10) | (1 << 20)
	GX_BP 0x8C, CACHE_EVEN
	GX_BP 0x90, CACHE_ODD
	GX_BP 0x94, TEX >> 5
	GX_BP 0x81, 0
	GX_BP 0x85, 0
	GX_BP 0x89, 7 | (3 << 10) | (1 << 20)
	GX_BP 0x8D, CACHE_EVEN + (0x8000 >> 5)
	GX_BP 0x91, CACHE_ODD + (0x8000 >> 5)
	GX_BP 0x95, ITEX >> 5
	GX_BP 0x66, 0x1000
	GX_BP 0x66, 0x1100
	GX_BP 0x30, 7
	GX_BP 0x31, 3
	GX_BP 0x32, 7
	GX_BP 0x33, 3
	//indirect stage 0 : map 1 , texcoord 1 , no scale
	GX_BP 0x27, 1 | (1 << 3)
	GX_BP 0x25, 0
	//matrices : 0 = s <- s (1 texel per unit) , 1 = t <- u , 2 = s <- -s
	IMTX 0, 512, 0, 0, 0, 0, 0, 18
	IMTX 1, 0, 0, 0, 0, 0, 512, 18
	IMTX 2, -512, 0, 0, 0, 0, 0, 18

	STAGES 1
	ORDER 0, 0, 1, 0
	CENV 0, ZERO, ZERO, ZERO, TEXC
	AENV 0
	//0 : no indirect : texel (1 , 1)
	ICMD 0, 0, 0, 0, 0, 0, 0, 0, 0
	RECT 0.0, 16.0, 0.15625, 0.3125
	//1 : s + 2 : (3 , 1)
	ICMD 0, 0, 0, 1, 0, 1, 0, 0, 0
	RECT 16.0, 32.0, 0.15625, 0.3125
	//2 : t + u (2) through matrix 1 : (1 , 3)
	ICMD 0, 0, 0, 4, 0, 2, 0, 0, 0
	RECT 32.0, 48.0, 0.15625, 0.3125
	//3 : s wrapped to 16 texels : 17.25 -> 1.25 , + 2 : (3 , 1) (clamped w/o the wrap : 7)
	ICMD 0, 0, 0, 1, 0, 1, 5, 0, 0
	RECT 48.0, 64.0, 2.15625, 0.3125
	//4 : add prev : stage 0 (1.25 + 2) , stage 1 its coordinate wrapped to 0 + 2 + stage 0's : (5 , 1)
	STAGES 2
	ORDER 0, 0, 1, 0, 0, 0, 1, 0
	ICMD 0, 0, 0, 1, 0, 1, 0, 0, 0
	ICMD 1, 0, 0, 1, 0, 1, 6, 6, 1
	CENV 1, ZERO, ZERO, ZERO, TEXC
	AENV 1
	RECT 64.0, 80.0, 0.15625, 0.3125
	//5 : bump alpha (s , 8 bit : 0x82 & 0xF8) as the rasterized color
	STAGES 1
	ORDER 0, 0, 0, 5
	ICMD 0, 0, 0, 0, 1, 0, 0, 0, 0
	CENV 0, ZERO, ZERO, ZERO, RASC
	RECT 80.0, 96.0, 0.15625, 0.3125
	//6 : normalized : 0x80 | 0x80 >> 5
	ORDER 0, 0, 0, 6
	RECT 96.0, 112.0, 0.15625, 0.3125
	//7 : s - 2 through a negative entry : 5.25 -> 3.25 , t 2.25 : (3 , 2)
	ORDER 0, 0, 1, 0
	CENV 0, ZERO, ZERO, ZERO, TEXC
	ICMD 0, 0, 0, 1, 0, 3, 0, 0, 0
	RECT 112.0, 128.0, 0.65625, 0.5625

	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 1, r3, 1

	PEEK 10, 8, 8, 0x111111
	PEEK 11, 24, 8, 0x313131
	PEEK 12, 40, 8, 0x131313
	PEEK 13, 56, 8, 0x313131
	PEEK 14, 72, 8, 0x515151
	PEEK 15, 88, 8, 0x808080
	PEEK 16, 104, 8, 0x848484
	PEEK 17, 120, 8, 0x323232
	TEST_END
