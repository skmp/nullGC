//gx vertex loader , supervisor : 8x8 flat quads , each through a different vertex format , read back by efb peek
//positions : s16 , u8 , s16 w/ 4 fraction bits , f32 xyz , u16 w/ 2 fraction bits , s8 through a pos matrix
//picked by a pnmtx index in the stream , index8 s16 , index16 f32 (+ direct nbt , texcoords and a texmtx index
//in the stream , unused by the pipeline but they have to be skipped right)
//a display list : quad 8 in quad 0's format , drawn from a list in ram (cp 0x40)
//colors : rgba8888 , rgb565 , rgb888 , rgb888x , rgba4444 , rgba6666 , index16 rgba8888 , index8 rgb565
//a quad lands on its pixels only if the position decodes right , its color only if the color decodes right
//the scene : ortho projection + viewport mapping object x/y to efb pixels , pos matrix 0 identity , one color
//channel straight from the vertex (no lighting) , one tev stage passing the rasterized color , no z ,
//no blending , rgb8_z24 efb
//no oracle (gc hardware) , expected values from the public vcd/vat/xf/bp descriptions (yagcd) ; color
//expansion to 8 bits is bit replication (n bit x -> x << (8-n) | x >> (2n-8))
//ngc-no-oracle
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define ARR 0x00410000
#define DL 0x00412000
#define UNC 0xC0000000

#define VCD_LO 0x50
#define VCD_HI 0x60
#define VAT_A 0x70
#define VAT_B 0x80
#define VAT_C 0x90
#define ARR_BASE 0xA0
#define ARR_STRIDE 0xB0

//vat a fields
#define POS(cnt, f, sh) ((cnt) | ((f) << 1) | ((sh) << 4))
#define NRM(cnt, f) (((cnt) << 9) | ((f) << 10))
#define CLR0(f) ((1 << 13) | ((f) << 14))
#define TEX0(cnt, f, sh) (((cnt) << 21) | ((f) << 22) | ((sh) << 25))
#define DEQ (1 << 30)
#define U8 0
#define S8 1
#define U16 2
#define S16 3
#define F32 4

//quad q at x 16+32q , y 32 , 8x8
#define QX(q) (16 + 32 * (q))
#define QY 32

	T_EXC_STUB 0x500

	//efb pixel (x , y) rgb == val
	.macro PEEK id, x, y, val
	LI32 r9, GX_EFB | ((\x) << 2) | ((\y) << 12)
	lwz r9, 0(r9)
	clrlwi r9, r9, 8
	CHECK \id, r9, \val
	.endm

	//the 4 corners of quad q , as fmt values (scale : stream units per pixel)
	.macro Q_S16 q, scale
	GX_U16 QX(\q) * (\scale)
	GX_U16 QY * (\scale)
	.endm

	//uncached ram stores , r29 = pointer
	.macro RW v
	LI32 r8, \v
	stw r8, 0(r29)
	addi r29, r29, 4
	.endm
	.macro RH v
	li r8, 0
	ori r8, r8, (\v) & 0xFFFF
	sth r8, 0(r29)
	addi r29, r29, 2
	.endm

	TEST_BEGIN
	T_EE_OFF
	LI32 r31, GX_PE_REGS
	li r9, GX_ISR_TOKEN | GX_ISR_FINISH
	sth r9, GX_PE_ISR(r31)

	//arrays : pos s16 xy , stride 4 , corners of quad 6 at elements 4-7
	LI32 r29, UNC | ARR
	.rept 4
	RW 0xDEADBEEF
	.endr
	RH QX(6)
	RH QY
	RH QX(6) + 8
	RH QY
	RH QX(6) + 8
	RH QY + 8
	RH QX(6)
	RH QY + 8
	//clr rgba8888 , stride 8 , entry 2 is the one used
	LI32 r29, UNC | ARR + 0x100
	.rept 4
	RW 0x01010101
	.endr
	RW 0x9AB0C0FF
	//pos f32 xyz , stride 12 , quad 7 corners at elements 0x100-0x103 (index16)
	LI32 r29, UNC | ARR + 0x1000 + 0x100 * 12
	.irp c, 0, 1, 2, 3
	.if (\c == 0) || (\c == 3)
	RW 0x43700000//240.0 = QX(7)
	.else
	RW 0x43780000//248.0
	.endif
	.if \c < 2
	RW 0x42000000//32.0
	.else
	RW 0x42200000//40.0
	.endif
	RW 0
	.endr
	//clr rgb565 , stride 2 , entry 1 = pure green
	LI32 r29, UNC | ARR + 0x200
	RH 0xFFFF
	RH 0x07E0
	//display list (64 bytes) : nop , quads vat 0 x4 (s16 xy , rgba8888) , nops to the end
	LI32 r29, UNC | DL
	RW 0x00800004
	.irp c, 0, 1, 2, 3
	RW ((QX(8) + ((\c == 1) || (\c == 2)) * 8) << 16) | (QY + (\c >> 1) * 8)
	RW 0x2468ACFF
	.endr
	.rept 7
	RW 0
	.endr
	sync

	GX_FIFO_INIT FIFO, FIFO_SIZE

	//xf : identity pos matrix 0 , matrix 3 (rows 12-14) translates by (QX(5) + 4 , QY + 4)
	GX_XF_N 0, 12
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
	GX_XF_N 12, 12
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 180.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 36.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	//viewport 640x528 : scale (320 , -264 , 2^24-1) , offset (320+342 , 264+342 , 2^24-1)
	GX_XF_N 0x101A, 6
	GX_F32 320.0
	GX_F32 -264.0
	GX_F32 16777215.0
	GX_F32 662.0
	GX_F32 606.0
	GX_F32 16777215.0
	//ortho : x' = x/320 - 1 , y' = 1 - y/264 , z' = -0.5
	GX_XF_N 0x1020, 7
	GX_F32 0.003125
	GX_F32 -1.0
	GX_F32 -0.003787878787878788
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -0.5
	GX_U32 1
	//one color channel , material from the vertex , no lighting ; no texgens ; matrix index defaults 0
	GX_XF 0x1008, 1
	GX_XF 0x1009, 1
	GX_XF 0x100E, 1
	GX_XF 0x1010, 1
	GX_XF 0x103F, 0
	GX_XF 0x1018, 0
	GX_XF 0x1019, 0
	GX_CP 0x30, 0
	GX_CP 0x40, 0

	//bp : 1 color , 1 tev stage , no culling ; stage 0 color/alpha = ras ; identity swap tables ;
	//alpha test always ; no z ; color/alpha update , no blend ; rgb8_z24 ; scissor = the whole efb
	GX_BP 0x00, 0x10
	GX_BP 0x28, 0
	GX_BP 0xC0, 0x08FFFA
	GX_BP 0xC1, 0x08FFD0
	GX_BP 0xF6, 4
	GX_BP 0xF7, 0xE
	GX_BP 0xF8, 4
	GX_BP 0xF9, 0xE
	GX_BP 0xFA, 4
	GX_BP 0xFB, 0xE
	GX_BP 0xFC, 4
	GX_BP 0xFD, 0xE
	GX_BP 0xF3, 0x3F0000
	GX_BP 0x40, 0
	GX_BP 0x41, 0x18
	GX_BP 0x43, 0
	GX_BP 0x44, 3
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 527) | ((342 + 639) << 12)
	GX_BP 0x59, 171 | (171 << 10)

	//vats
	GX_CP VAT_A + 0, POS(0, S16, 0) | CLR0(5) | DEQ
	GX_CP VAT_A + 1, POS(0, U8, 0) | CLR0(0) | DEQ
	GX_CP VAT_A + 2, POS(0, S16, 4) | CLR0(1) | DEQ
	GX_CP VAT_A + 3, POS(1, F32, 0) | CLR0(2) | DEQ
	GX_CP VAT_A + 4, POS(0, U16, 2) | CLR0(3) | DEQ
	GX_CP VAT_A + 5, POS(0, S8, 0) | CLR0(4) | DEQ
	GX_CP VAT_A + 6, POS(0, S16, 0) | CLR0(5) | DEQ
	//vat 7 : nbt s8 , tex0 st u16 shift 3 , clr0 565 (as the array)
	GX_CP VAT_A + 7, POS(1, F32, 0) | NRM(1, S8) | CLR0(0) | TEX0(1, U16, 3) | DEQ
	GX_CP ARR_BASE + 0, ARR
	GX_CP ARR_STRIDE + 0, 4
	GX_CP ARR_BASE + 2, ARR + 0x100
	GX_CP ARR_STRIDE + 2, 8

	//quads 0-4 : pos + clr0 direct
	GX_CP VCD_LO, (1 << 9) | (1 << 13)
	GX_CP VCD_HI, 0
	//q0 s16 , rgba8888
	GX_DRAW GX_QUADS, 0, 4
	.irp c, 0, 1, 2, 3
	GX_U16 QX(0) + ((\c == 1) || (\c == 2)) * 8
	GX_U16 QY + (\c >> 1) * 8
	GX_U32 0x112233FF
	.endr
	//q1 u8 , rgb565 0x5ACB
	GX_DRAW GX_QUADS, 1, 4
	.irp c, 0, 1, 2, 3
	GX_U8 QX(1) + ((\c == 1) || (\c == 2)) * 8
	GX_U8 QY + (\c >> 1) * 8
	GX_U16 0x5ACB
	.endr
	//q2 s16 / 16 , rgb888
	GX_DRAW GX_QUADS, 2, 4
	.irp c, 0, 1, 2, 3
	GX_U16 (QX(2) + ((\c == 1) || (\c == 2)) * 8) * 16
	GX_U16 (QY + (\c >> 1) * 8) * 16
	GX_U8 0x44
	GX_U8 0x55
	GX_U8 0x66
	.endr
	//q3 f32 xyz , rgb888x
	GX_DRAW GX_QUADS, 3, 4
	.irp c, 0, 1, 2, 3
	.if (\c == 1) || (\c == 2)
	GX_F32 120.0
	.else
	GX_F32 112.0
	.endif
	.if \c < 2
	GX_F32 32.0
	.else
	GX_F32 40.0
	.endif
	GX_F32 0.0
	GX_U32 0x778899AA
	.endr
	//q4 u16 / 4 , rgba4444
	GX_DRAW GX_QUADS, 4, 4
	.irp c, 0, 1, 2, 3
	GX_U16 (QX(4) + ((\c == 1) || (\c == 2)) * 8) * 4
	GX_U16 (QY + (\c >> 1) * 8) * 4
	GX_U16 0xC3A5
	.endr
	//q5 : pnmtx index 3 in the stream , s8 corners around the matrix's translation , rgba6666
	GX_CP VCD_LO, 1 | (1 << 9) | (1 << 13)
	GX_DRAW GX_QUADS, 5, 4
	.irp c, 0, 1, 2, 3
	GX_U8 3
	GX_U8 (((\c == 1) || (\c == 2)) * 8 - 4)
	GX_U8 ((\c >> 1) * 8 - 4)
	GX_U8 0x3F
	GX_U8 0x0A
	GX_U8 0x95
	.endr
	//q6 : pos index8 (elements 4-7) , clr0 index16 (entry 2)
	GX_CP VCD_LO, (2 << 9) | (3 << 13)
	GX_DRAW GX_QUADS, 6, 4
	.irp c, 4, 5, 6, 7
	GX_U8 \c
	GX_U16 2
	.endr
	//q7 : tex0 mtx idx , pos index16 (array 0 moved) , direct nbt , clr0 index8 , tex0 direct
	GX_CP ARR_BASE + 0, ARR + 0x1000
	GX_CP ARR_STRIDE + 0, 12
	GX_CP ARR_STRIDE + 2, 2
	GX_CP ARR_BASE + 2, ARR + 0x200
	GX_CP VCD_LO, (1 << 1) | (3 << 9) | (1 << 11) | (2 << 13)
	GX_CP VCD_HI, 1
	GX_DRAW GX_QUADS, 7, 4
	.irp c, 0, 1, 2, 3
	GX_U8 30
	GX_U16 0x100 + \c
	.rept 9
	GX_U8 0x40
	.endr
	GX_U8 1
	GX_U16 0x1234
	GX_U16 0x5678
	.endr
	//q8 : from the display list , w/ q0's vcd
	GX_CP VCD_LO, (1 << 9) | (1 << 13)
	GX_CP VCD_HI, 0
	GX_CALL_DL DL, 64
	GX_INVAL_VTX
	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 1, r3, 1

	//quad centers , then a pixel just outside quad 0 (left , above) and between quads 0 and 1 (still clear)
	PEEK 10, QX(0) + 4, QY + 4, 0x112233
	PEEK 11, QX(1) + 4, QY + 4, 0x5A595A
	PEEK 12, QX(2) + 4, QY + 4, 0x445566
	PEEK 13, QX(3) + 4, QY + 4, 0x778899
	PEEK 14, QX(4) + 4, QY + 4, 0xCC33AA
	PEEK 15, QX(5) + 4, QY + 4, 0x3CC3AA
	PEEK 16, QX(6) + 4, QY + 4, 0x9AB0C0
	PEEK 17, QX(7) + 4, QY + 4, 0x00FF00
	PEEK 18, QX(8) + 4, QY + 4, 0x2468AC
	//corners inside each quad : the 8x8 extent is right
	PEEK 20, QX(0), QY, 0x112233
	PEEK 21, QX(1) + 7, QY + 7, 0x5A595A
	PEEK 22, QX(2) + 7, QY, 0x445566
	PEEK 23, QX(3), QY + 7, 0x778899
	PEEK 24, QX(4) + 7, QY + 7, 0xCC33AA
	PEEK 25, QX(5), QY, 0x3CC3AA
	PEEK 26, QX(6) + 7, QY + 7, 0x9AB0C0
	PEEK 27, QX(7), QY + 7, 0x00FF00
	PEEK 28, QX(8) + 7, QY, 0x2468AC
	PEEK 30, QX(0) - 1, QY, 0
	PEEK 31, QX(0), QY - 1, 0
	PEEK 32, QX(0) + 8, QY + 4, 0
	PEEK 33, QX(5) + 8, QY + 8, 0
	PEEK 34, QX(7) + 8, QY + 4, 0
	PEEK 35, QX(8) + 8, QY + 4, 0

	TEST_END
