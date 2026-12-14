//gx tev , supervisor : 16x16 rects drawn through the whole pipe (vertex color -> tev -> efb) , each w/ its own
//tev setup , read back through the cpu efb aperture (rgb , efb format rgb8_z24) :
//rasterized color , konst regs + konst selections , color regs , add / subtract w/ clamp , bias + scale ,
//halving , alpha unit into a color input , compare ops (rgb8 > , bgr24 == , r8 >) , swap tables ,
//register outputs over 3 stages , unclamped (s11) intermediate values , alpha test w/ and / or / xor
//no oracle (gc hardware) ; register layouts from public gx register descriptions (yagcd) , expected values
//worked out by hand from the documented combiner formula out = (d +- ((1-c)a + cb) + bias) * scale ,
//operands chosen so the result is exact (c = 0 or 1 , even halvings) and does not depend on rounding
//ngc-no-oracle
//ngc-args: --gx-inline
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000
#define VCOL 0x10203040

	//color inputs , alpha inputs
	.set CPREV, 0
	.set APREV, 1
	.set C0, 2
	.set A0, 3
	.set C1, 4
	.set C2, 6
	.set RASC, 10
	.set RASA, 11
	.set ONE, 12
	.set KONST, 14
	.set ZERO, 15
	.set XPREV, 0
	.set XRAS, 5
	.set XKONST, 6
	.set XZERO, 7

	//tev stage s color unit : a b c d , bias (0 , 1 +0.5 , 2 -0.5 , 3 compare) , sub , clamp , scale , dest
	.macro CENV s, a, b, c, d, bias=0, sub=0, clamp=1, scale=0, dest=0
	GX_BP 0xC0 + (\s) * 2, (\d) | ((\c) << 4) | ((\b) << 8) | ((\a) << 12) | ((\bias) << 16) | ((\sub) << 18) | ((\clamp) << 19) | ((\scale) << 20) | ((\dest) << 22)
	.endm
	//alpha unit , + ras swap table
	.macro AENV s, a, b, c, d, bias=0, sub=0, clamp=1, scale=0, dest=0, rswap=0
	GX_BP 0xC1 + (\s) * 2, (\rswap) | ((\d) << 4) | ((\c) << 7) | ((\b) << 10) | ((\a) << 13) | ((\bias) << 16) | ((\sub) << 18) | ((\clamp) << 19) | ((\scale) << 20) | ((\dest) << 22)
	.endm
	//ksel reg i (stages 2i , 2i+1) , keeps the identity swap table bits
	.macro KSEL i, kc0, ka0, kc1=0, ka1=0
	GX_BP 0xF6 + (\i), (4 + ((\i) & 1) * 10) | ((\kc0) << 4) | ((\ka0) << 9) | ((\kc1) << 14) | ((\ka1) << 19)
	.endm
	//tev reg r (0 prev , 1-3 c0-c2) , konst k = 1 : konst reg r
	.macro TREG r, k, cr, cg, cb, ca
	GX_BP 0xE0 + (\r) * 2, (\cr) | ((\ca) << 12) | ((\k) << 23)
	GX_BP 0xE1 + (\r) * 2, (\cb) | ((\cg) << 12) | ((\k) << 23)
	.endm
	.macro STAGES n
	GX_BP 0x00, (1 << 4) | (((\n) - 1) << 10)
	.endm
	//alpha test : compares (0 never 1 lt 2 eq 3 le 4 gt 5 ne 6 ge 7 always) , refs , logic (and or xor xnor)
	.macro ATEST c0, r0, c1, r1, logic
	GX_BP 0xF3, (\r0) | ((\r1) << 8) | ((\c0) << 16) | ((\c1) << 19) | ((\logic) << 22)
	.endm

	.macro VTX x, y
	GX_F32 \x
	GX_F32 \y
	GX_F32 0.0
	GX_U32 VCOL
	.endm
	//rect [x , x+16) x [0 , 16)
	.macro RECT x, x1
	GX_DRAW GX_QUADS, 0, 4
	VTX \x, 0.0
	VTX \x1, 0.0
	VTX \x1, 16.0
	VTX \x, 16.0
	.endm

	//efb pixel (x , y) rgb
	.macro PEEK id, x, y, val
	LI32 r9, GX_EFB + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	clrlwi r9, r9, 8
	CHECK \id, r9, \val
	.endm

	//pass the rasterized color
	.macro PASSCLR
	STAGES 1
	CENV 0, ZERO, ZERO, ZERO, RASC
	AENV 0, XZERO, XZERO, XZERO, XRAS
	.endm

	TEST_BEGIN
	T_EE_OFF
	GX_FIFO_INIT FIFO, FIFO_SIZE

	//vertex : pos xyz f32 , color0 rgba8 , direct
	GX_CP 0x50, (1 << 9) | (1 << 13)
	GX_CP 0x60, 0
	GX_CP 0x70, 1 | (4 << 1) | (1 << 13) | (5 << 14)
	GX_CP 0x30, 0
	//xf : identity pos matrix 0 , 1 color from the vertex , no lighting , no texgens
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
	GX_XF 0x1008, 1
	GX_XF 0x1009, 1
	GX_XF 0x100E, 1
	GX_XF 0x1010, 1
	GX_XF 0x103F, 0
	//viewport 640x480 at 0,0 (su bias 342) , orthographic 0..640 x 0..480 , z -0.5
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
	//bp : scissor 640x480 , no offset , z off , color + alpha update , rgb8_z24 , both field lines , identity swap tables ,
	//alpha test always , stage 0 : color 0 , no texture
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 479) | ((342 + 639) << 12)
	GX_BP 0x59, 171 | (171 << 10)
	GX_BP 0x40, 0
	GX_BP 0x41, 0x18
	GX_BP 0x43, 0
	GX_BP 0x44, 3
	GX_BP 0x28, 0
	GX_BP 0x29, 0
	KSEL 0, 0, 0
	KSEL 1, 0, 0
	KSEL 2, 0, 0
	KSEL 3, 0, 0
	KSEL 4, 0, 0
	KSEL 5, 0, 0
	KSEL 6, 0, 0
	KSEL 7, 0, 0
	ATEST 7, 0, 7, 0, 0

	//0 : rasterized color
	PASSCLR
	RECT 0.0, 16.0
	//1 : konst 0 rgb (sel 12)
	TREG 0, 1, 0x11, 0x22, 0x33, 0x44
	KSEL 0, 12, 28
	CENV 0, ZERO, ZERO, ZERO, KONST
	RECT 16.0, 32.0
	//2 : c0 + ras (b * 1)
	TREG 1, 0, 0x40, 0x50, 0x60, 0
	CENV 0, ZERO, RASC, ONE, C0
	RECT 32.0, 48.0
	//3 : ras - c0 , clamped at 0
	TREG 1, 0, 0x08, 0x30, 0x10, 0
	CENV 0, ZERO, C0, ONE, RASC, 0, 1
	RECT 48.0, 64.0
	//4 : (c0 - 0.5) * 2 : 0x20 -> 0 , 0xA0 -> 0x40 , 0xC0 -> 0x80
	TREG 1, 0, 0x20, 0xA0, 0xC0, 0
	CENV 0, ZERO, ZERO, ZERO, C0, 2, 0, 1, 1
	RECT 64.0, 80.0
	//5 : c0 / 2
	TREG 1, 0, 0x80, 0x40, 0xFE, 0
	CENV 0, ZERO, ZERO, ZERO, C0, 0, 0, 1, 3
	RECT 80.0, 96.0
	//6 : alpha : ras a + konst 0 a (0x40 + 0x44 through a w/ c = 0) , stage 1 color = aprev
	STAGES 2
	KSEL 0, 12, 28
	AENV 0, XKONST, XZERO, XZERO, XRAS
	CENV 0, ZERO, ZERO, ZERO, ZERO
	CENV 1, ZERO, ZERO, ZERO, APREV
	AENV 1, XZERO, XZERO, XZERO, XPREV
	RECT 96.0, 112.0
	//7 : rgb8 > : ras (10 20 30) > c0 (10 10 40) per component -> d (c1) + c (konst 0)
	STAGES 1
	KSEL 0, 12, 0
	TREG 1, 0, 0x10, 0x10, 0x40, 0
	TREG 2, 0, 1, 2, 3, 0
	CENV 0, RASC, C0, KONST, C1, 3, 0, 1, 3
	AENV 0, XZERO, XZERO, XZERO, XRAS
	RECT 112.0, 128.0
	//8 : bgr24 == : c0 == c1 -> 0 + 1
	TREG 1, 0, 5, 6, 7, 0
	TREG 2, 0, 5, 6, 7, 0
	CENV 0, C0, C1, ONE, ZERO, 3, 1, 1, 2
	RECT 128.0, 144.0
	//9 : r8 > : 5 > 5 is false -> d (ras) only
	CENV 0, C0, C1, ONE, RASC, 3, 0, 1, 0
	RECT 144.0, 160.0
	//10 : ras through swap table 1 = (b r g a)
	GX_BP 0xF8, 2 | (0 << 2)
	GX_BP 0xF9, 1 | (3 << 2)
	CENV 0, ZERO, ZERO, ZERO, RASC
	AENV 0, XZERO, XZERO, XZERO, XRAS, 0, 0, 1, 0, 0, 1
	RECT 160.0, 176.0
	KSEL 2, 0, 0
	KSEL 3, 0, 0
	//11 : konst 0 b replicated (sel 24) , konst 3 (sel 15) is untouched (0)
	KSEL 0, 24, 0
	CENV 0, ZERO, ZERO, ZERO, KONST
	AENV 0, XZERO, XZERO, XZERO, XRAS
	RECT 176.0, 192.0
	//12 : 3 stages through the regs : c1 = 2 ras , c2 = 2 c1 , prev = c2 - ras
	STAGES 3
	CENV 0, ZERO, RASC, ONE, RASC, 0, 0, 1, 0, 2
	CENV 1, ZERO, C1, ONE, C1, 0, 0, 1, 0, 3
	CENV 2, ZERO, RASC, ONE, C2, 0, 1, 1, 0, 0
	AENV 1, XZERO, XZERO, XZERO, XRAS
	AENV 2, XZERO, XZERO, XZERO, XRAS
	RECT 192.0, 208.0
	//13 : s11 intermediate : c1 = (ras + 0.5) * 2 unclamped (288 320 352) , prev = (c1 - 0.5) / 2
	STAGES 2
	CENV 0, ZERO, ZERO, ZERO, RASC, 1, 0, 0, 1, 2
	CENV 1, ZERO, ZERO, ZERO, C1, 2, 0, 1, 3, 0
	RECT 208.0, 224.0
	//14 : alpha test fails (0x40 > 0x40 and always) : the rasterized color drawn first stays
	PASSCLR
	RECT 224.0, 240.0
	ATEST 4, 0x40, 7, 0, 0
	CENV 0, ZERO, ZERO, ZERO, ONE
	RECT 224.0, 240.0
	//15 : or : 0x40 > 0x80 or 0x40 == 0x40 passes
	ATEST 7, 0, 7, 0, 0
	PASSCLR
	RECT 240.0, 256.0
	ATEST 4, 0x80, 2, 0x40, 1
	CENV 0, ZERO, ZERO, ZERO, ONE
	RECT 240.0, 256.0
	//16 : xor of two true compares (0x40 < 0x80 , 0x40 != 0) fails , xnor passes (17)
	ATEST 7, 0, 7, 0, 0
	PASSCLR
	RECT 256.0, 272.0
	RECT 272.0, 288.0
	CENV 0, ZERO, ZERO, ZERO, ONE
	ATEST 1, 0x80, 5, 0, 2
	RECT 256.0, 272.0
	ATEST 1, 0x80, 5, 0, 3
	RECT 272.0, 288.0
	ATEST 7, 0, 7, 0, 0

	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 1, r3, 1

	PEEK 10, 8, 8, 0x102030
	PEEK 11, 24, 8, 0x112233
	PEEK 12, 40, 8, 0x507090
	PEEK 13, 56, 8, 0x080020
	PEEK 14, 72, 8, 0x004080
	PEEK 15, 88, 8, 0x40207F
	PEEK 16, 104, 8, 0x848484
	PEEK 17, 120, 8, 0x012403
	PEEK 18, 136, 8, 0xFFFFFF
	PEEK 19, 152, 8, 0x102030
	PEEK 20, 168, 8, 0x301020
	PEEK 21, 184, 8, 0x333333
	PEEK 22, 200, 8, 0x306090
	PEEK 23, 216, 8, 0x506070
	PEEK 24, 232, 8, 0x102030
	PEEK 25, 248, 8, 0xFFFFFF
	PEEK 26, 264, 8, 0x102030
	PEEK 27, 280, 8, 0xFFFFFF
	//rect edges : the corners of rect 0 are in , the pixels past it are rect 1's
	PEEK 30, 0, 0, 0x102030
	PEEK 31, 15, 15, 0x102030
	PEEK 32, 16, 0, 0x112233
	TEST_END
