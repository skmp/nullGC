//gx textures on screen , supervisor : textured quads read back by efb peek
//  formats : an 8x8 texture of each format (I4 I8 IA4 IA8 RGB565 RGB5A3 RGBA8 , CI4/CI8/CI14X2 w/ IA8/RGB565/
//  RGB5A3 palettes from tlut loads , CMPR) drawn 1 texel per pixel , color (tev = texc) and alpha (tev = texa)
//  wrap : clamp/repeat/mirror on s and t (texcoords -1..3 , 1 texel per pixel) , bilinear magnification
//  mips : 4 level rgba8 (one solid color per level) , nearest mip by quad size , lod bias , max lod , mips off
//  tmem : textures preloaded into tmem (plain and rgba8 split) are read from there , not from ram
//  cache : a ram texture the cpu rewrote reads stale until BP 0x66 invalidates , a tlut load changes a ci
//  texture w/o an invalidate
//the scene (as gx_vtx_fmt) : ortho projection + viewport mapping object x/y to efb pixels , pos matrix 0
//identity (also the texmtx : texgen 0 = tex0 through rows 0/1) , no color channels , 1 texgen , 1 tev stage
//(texture color or alpha) , no z , no blending , rgb8_z24 efb , texcoord scale = the texture size
//no oracle (gc hardware) , expected texels worked out from the public texture format / texture mode register
//descriptions (yagcd) : n bit fields widen by bit replication , intensity goes to r g b (and a for I4/I8) ,
//cmpr : s3tc like blocks , but the mixes reported from console tests (not in the docs) : 5/8 3/8 when
//color0 > color1 (>> 3) , else 1/2 and index 3 = that average w/ alpha 0
//nullGC model choices checked here (see src/gc/gx/tex/tex.cpp) : the cmpr mixes truncate , bilinear weights
//have 6 fraction bits and truncate , the nearest mip level is the lod rounded , the cache is not coherent w/ cpu writes
//ngc-no-oracle
#include "test.h"
#include "gx.h"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000

//texture formats
#define I4 0
#define I8 1
#define IA4 2
#define IA8 3
#define RGB565 4
#define RGB5A3 5
#define RGBA8 6
#define CI4 8
#define CI8 9
#define CI14X2 10
#define CMPR 14

//BP_TX_MODE0 : wrap s/t , mag linear , min filter , lod bias (1/32) ; MODE1 : min/max lod (1/16)
#define WRAP(s, t) ((s) | ((t) << 2))
#define CLAMP 0
#define REPEAT 1
#define MIRROR 2
#define MAG_LIN (1 << 4)
#define MIN(f) ((f) << 5)
#define BIAS(b) (((b) & 0xFF) << 9)
#define LOD(lo, hi) ((lo) | ((hi) << 8))
//tmem cache regions for ram textures (32k even at 0 , 32k odd at 0x80000 , like the sdk default)
#define CACHE_EVEN ((0x00000 >> 5) | (3 << 15) | (3 << 18))
#define CACHE_ODD ((0x80000 >> 5) | (3 << 15) | (3 << 18))
#define PRELOADED (1 << 21)

//tev stage 0 color = texc / texa , alpha = texa
#define TEV_TEXC 0x08FFF8
#define TEV_TEXA 0x08FFF9

//format quads at x QX(i) , color row y 16 , alpha row y 32
#define QX(i) (16 + 16 * (i))

	T_EXC_STUB 0x500

	//efb pixel (x , y) rgb == val
	.macro PEEK id, x, y, val
	LI32 r9, GX_EFB | ((\x) << 2) | ((\y) << 12)
	lwz r9, 0(r9)
	clrlwi r9, r9, 8
	CHECK \id, r9, \val
	.endm

	//bp reg <- physical address of lbl >> 5 (r9)
	.macro GX_BP_ADDR reg, lbl
	lis r9, (\lbl)@ha
	addi r9, r9, (\lbl)@l
	clrlwi r9, r9, 3
	srwi r9, r9, 5
	GX_BP_R \reg, r9
	.endm

	//map 0 = w x h of fmt at lbl , texcoord 0 scaled to its size
	.macro TEXMAP lbl, fmt, w, h, m0, m1
	GX_BP 0x80, \m0
	GX_BP 0x84, \m1
	GX_BP 0x88, ((\w) - 1) | (((\h) - 1) << 10) | ((\fmt) << 20)
	GX_BP 0x8C, CACHE_EVEN
	GX_BP 0x90, CACHE_ODD
	GX_BP_ADDR 0x94, \lbl
	GX_BP 0x30, (\w) - 1
	GX_BP 0x31, (\h) - 1
	.endm

	//n 32 byte lines of palette at lbl -> tlut lines ofs * 16 .. (tmem 0x80000 + ofs * 512 , an entry a line)
	.macro TLUT_LOAD lbl, ofs, n
	GX_BP_ADDR 0x64, \lbl
	GX_BP 0x65, (\ofs) | ((\n) << 10)
	.endm

	//quad at (x , y) , w x h pixels , texcoords s0..s1 , t0..t1 (literal floats)
	.macro TQUAD x, y, w, h, s0=0.0, t0=0.0, s1=1.0, t1=1.0
	GX_DRAW GX_QUADS, 0, 4
	GX_U16 \x
	GX_U16 \y
	GX_F32 \s0
	GX_F32 \t0
	GX_U16 (\x) + (\w)
	GX_U16 \y
	GX_F32 \s1
	GX_F32 \t0
	GX_U16 (\x) + (\w)
	GX_U16 (\y) + (\h)
	GX_F32 \s1
	GX_F32 \t1
	GX_U16 \x
	GX_U16 (\y) + (\h)
	GX_F32 \s0
	GX_F32 \t1
	.endm

	//format quad i : color at y 16 , alpha at y 32 (alpha 1)
	.macro FQUAD i, alpha=0
	GX_BP 0xC0, TEV_TEXC
	TQUAD QX(\i), 16, 8, 8
	.if \alpha
	GX_BP 0xC0, TEV_TEXA
	TQUAD QX(\i), 32, 8, 8
	.endif
	.endm

	TEST_BEGIN
	T_EE_OFF
	LI32 r31, GX_PE_REGS
	li r9, GX_ISR_TOKEN | GX_ISR_FINISH
	sth r9, GX_PE_ISR(r31)

	GX_FIFO_INIT FIFO, FIFO_SIZE

	//xf : identity matrix 0 , viewport 640x528 , ortho (as gx_vtx_fmt)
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
	GX_XF_N 0x101A, 6
	GX_F32 320.0
	GX_F32 -264.0
	GX_F32 16777215.0
	GX_F32 662.0
	GX_F32 606.0
	GX_F32 16777215.0
	GX_XF_N 0x1020, 7
	GX_F32 0.003125
	GX_F32 -1.0
	GX_F32 -0.003787878787878788
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -0.5
	GX_U32 1
	//no colors , 1 texcoord in ; no color channels ; 1 texgen : regular , st , ab11 , source row 5 (tex0) ,
	//matrix index 0 ; no dual tex
	GX_XF 0x1008, 0x10
	GX_XF 0x1009, 0
	GX_XF 0x103F, 1
	GX_XF 0x1040, 5 << 7
	GX_XF 0x1012, 0
	GX_XF 0x1018, 0
	GX_XF 0x1019, 0
	GX_CP 0x30, 0
	GX_CP 0x40, 0

	//bp : 1 texgen , no colors , 1 tev stage , no culling ; stage 0 : map 0 , coord 0 , no color channel ;
	//identity swap tables ; alpha test always ; no z ; color/alpha update , no blend ; rgb8_z24 ; both field
	//lines ; scissor = the whole efb
	GX_BP 0x00, 0x01
	GX_BP 0x28, 0x40 | (7 << 7)
	GX_BP 0xC0, TEV_TEXC
	GX_BP 0xC1, 0x08FFC0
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
	GX_BP 0x66, 0x1000
	GX_BP 0x66, 0x1100

	//vertex : s16 xy , f32 st
	GX_CP 0x70, (3 << 1) | (1 << 21) | (4 << 22)
	GX_CP 0x50, 1 << 9
	GX_CP 0x60, 1

	//palettes (tlut lines , an entry a 32 byte line , a lookup reads line base << 4 | idx) : ci4 ia8 at line 0 , ci8
	//rgb565 at line 0x10 , ci14x2 rgb5a3 based at line 0x100 , its 64 entries used (0x1000-0x103F) at lines 0x1100-0x113F
	TLUT_LOAD pal_ia8, 0, 1
	TLUT_LOAD pal_565, 1, 4
	TLUT_LOAD pal_5a3, 0x110, 4

	//formats
	TEXMAP t_i4, I4, 8, 8, 0, 0
	FQUAD 0
	TEXMAP t_i8, I8, 8, 8, 0, 0
	FQUAD 1, 1
	TEXMAP t_ia4, IA4, 8, 8, 0, 0
	FQUAD 2, 1
	TEXMAP t_ia8, IA8, 8, 8, 0, 0
	FQUAD 3, 1
	TEXMAP t_565, RGB565, 8, 8, 0, 0
	FQUAD 4
	TEXMAP t_5a3, RGB5A3, 8, 8, 0, 0
	FQUAD 5, 1
	TEXMAP t_rgba8, RGBA8, 8, 8, 0, 0
	FQUAD 6, 1
	GX_BP 0x98, 0x000 | (0 << 10)
	TEXMAP t_ci4, CI4, 8, 8, 0, 0
	FQUAD 7, 1
	GX_BP 0x98, 0x001 | (1 << 10)
	TEXMAP t_ci8, CI8, 8, 8, 0, 0
	FQUAD 8
	GX_BP 0x98, 0x010 | (2 << 10)
	TEXMAP t_ci14, CI14X2, 8, 8, 0, 0
	FQUAD 9
	TEXMAP t_cmpr, CMPR, 8, 8, 0, 0
	FQUAD 10, 1
	GX_BP 0xC0, TEV_TEXC

	//wrap , 4x4 rgba8 , 16x16 quads w/ texcoords -1..3 at y 48
	TEXMAP t_wrap, RGBA8, 4, 4, WRAP(CLAMP, REPEAT), 0
	TQUAD 16, 48, 16, 16, -1.0, -1.0, 3.0, 3.0
	TEXMAP t_wrap, RGBA8, 4, 4, WRAP(REPEAT, MIRROR), 0
	TQUAD 48, 48, 16, 16, -1.0, -1.0, 3.0, 3.0
	TEXMAP t_wrap, RGBA8, 4, 4, WRAP(MIRROR, CLAMP), 0
	TQUAD 80, 48, 16, 16, -1.0, -1.0, 3.0, 3.0
	//bilinear magnification , 2 pixels per texel
	TEXMAP t_wrap, RGBA8, 4, 4, MAG_LIN, 0
	TQUAD 112, 48, 8, 8

	//mips , 8x8 rgba8 , nearest mip (min filter 1) , max lod 3 , at y 80
	TEXMAP t_mip, RGBA8, 8, 8, MIN(1), LOD(0, 48)
	TQUAD 16, 80, 8, 8
	TQUAD 32, 80, 4, 4
	TQUAD 48, 80, 2, 2
	TQUAD 64, 80, 1, 1
	TQUAD 80, 80, 16, 16
	//bias +1
	TEXMAP t_mip, RGBA8, 8, 8, MIN(1) | BIAS(32), LOD(0, 48)
	TQUAD 112, 80, 8, 8
	//max lod 1
	TEXMAP t_mip, RGBA8, 8, 8, MIN(1), LOD(0, 16)
	TQUAD 128, 80, 2, 2
	//no mips : level 0
	TEXMAP t_mip, RGBA8, 8, 8, 0, 0
	TQUAD 144, 80, 2, 2

	//tmem : rgb565 preloaded (4 lines , type 2 : ram order for 16 bit texels) to 0x40000 , the map's ram address points
	//at the i8 texture
	GX_BP_ADDR 0x60, t_565
	GX_BP 0x61, 0x40000 >> 5
	GX_BP 0x62, 0
	GX_BP 0x63, 4 | (2 << 15)
	TEXMAP t_i8, RGB565, 8, 8, 0, 0
	GX_BP 0x8C, (0x40000 >> 5) | PRELOADED
	TQUAD 16, 112, 8, 8
	//rgba8 , 4 blocks split : ar to 0x48000 , gb to 0xC8000
	GX_BP_ADDR 0x60, t_rgba8
	GX_BP 0x61, 0x48000 >> 5
	GX_BP 0x62, 0xC8000 >> 5
	GX_BP 0x63, 4 | (3 << 15)
	TEXMAP t_i8, RGBA8, 8, 8, 0, 0
	GX_BP 0x8C, (0x48000 >> 5) | PRELOADED
	GX_BP 0x90, 0xC8000 >> 5
	TQUAD 32, 112, 8, 8

	//cache : i8 8x4 , all 0x30 , drawn , drained
	TEXMAP t_cache, I8, 8, 4, 0, 0
	TQUAD 16, 128, 8, 4
	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 1, r3, 1
	//cpu rewrites it (0xC0) , flushed to ram
	lis r10, t_cache@ha
	addi r10, r10, t_cache@l
	LI32 r11, 0xC0C0C0C0
	stw r11, 0(r10)
	stw r11, 4(r10)
	stw r11, 8(r10)
	stw r11, 12(r10)
	stw r11, 16(r10)
	stw r11, 20(r10)
	stw r11, 24(r10)
	stw r11, 28(r10)
	dcbf 0, r10
	sync
	//drawn again : the cached texels , then after the invalidate the new ones
	TQUAD 32, 128, 8, 4
	GX_BP 0x66, 0x1000
	GX_BP 0x66, 0x1100
	TQUAD 48, 128, 8, 4
	//ci4 w/ palette 0 , then another palette loaded over it , no invalidate
	GX_BP 0x98, 0x000 | (0 << 10)
	TEXMAP t_ci4, CI4, 8, 8, 0, 0
	TQUAD 64, 128, 8, 8
	TLUT_LOAD pal_ia8b, 0, 1
	TQUAD 80, 128, 8, 8

	GX_DRAW_DONE
	GX_WAIT_FINISH
	CHECK 2, r3, 1

	//formats , texel (x , y) of quad i is efb (QX(i) + x , 16 + y) , alpha row at y 32
	//i4 : row bytes 01 23 45 67 -> i = x * 0x11
	PEEK 10, QX(0) + 3, 16 + 5, 0x333333
	PEEK 11, QX(0) + 7, 16 + 0, 0x777777
	//i8 : 0x10 y + x , alpha = i
	PEEK 12, QX(1) + 2, 16 + 5, 0x525252
	PEEK 13, QX(1) + 7, 32 + 6, 0x676767
	//ia4 : a = y , i = x (4 bits)
	PEEK 14, QX(2) + 6, 16 + 3, 0x666666
	PEEK 15, QX(2) + 6, 32 + 3, 0x333333
	//ia8 : i = 0x20 x , a = 0x80 + 0x10 y
	PEEK 16, QX(3) + 5, 16 + 6, 0xA0A0A0
	PEEK 17, QX(3) + 5, 32 + 6, 0xE0E0E0
	//rgb565 : r 4x , g 8y , b 31-4x : (3 , 6) = 12 48 19 -> 63 C3 9C
	PEEK 18, QX(4) + 3, 16 + 6, 0x63C39C
	PEEK 19, QX(4) + 0, 16 + 0, 0x0000FF
	//rgb5a3 : x < 4 rgb555 (7x , 4y , 31) , else a3 = y , r4 = x , g4 = 15 , b4 = y
	PEEK 20, QX(5) + 1, 16 + 2, 0x3942FF
	PEEK 21, QX(5) + 1, 32 + 2, 0xFFFFFF
	PEEK 22, QX(5) + 6, 16 + 5, 0x66FF55
	PEEK 23, QX(5) + 6, 32 + 5, 0xB6B6B6
	//rgba8 : a 0x40 + 0x10 y , r 0x20 x , g 0x20 y , b 0xFF - 0x10 x
	PEEK 24, QX(6) + 7, 16 + 1, 0xE0208F
	PEEK 25, QX(6) + 7, 32 + 1, 0x505050
	PEEK 26, QX(6) + 2, 16 + 6, 0x40C0DF
	//ci4 : index x + 8 (y & 1) , ia8 palette i = 0xFF - 0x11 k , a = 0x11 k
	PEEK 27, QX(7) + 5, 16 + 1, 0x222222
	PEEK 28, QX(7) + 5, 32 + 1, 0xDDDDDD
	PEEK 29, QX(7) + 0, 16 + 2, 0xFFFFFF
	//ci8 : index 8y + x , rgb565 palette (k/2 , 63-k , k&31) : k 35 = 17 28 3 -> 8C 71 18
	PEEK 30, QX(8) + 3, 16 + 4, 0x8C7118
	//ci14x2 : index 0x1000 + 8y + x (top 2 bits set , ignored) , rgb5a3 palette (k&31 , k/2 , 10) :
	//k 50 = 18 25 10 -> 94 CE 52
	PEEK 31, QX(9) + 2, 16 + 6, 0x94CE52
	PEEK 32, QX(9) + 7, 16 + 7, 0xFFFF52
	//cmpr : tl red/green 4 color , tr blue/white 3 color , bl gray (index 0) , br blue (index 1)
	PEEK 33, QX(10) + 0, 16 + 0, 0xFF0000
	PEEK 34, QX(10) + 2, 16 + 1, 0x9F5F00
	PEEK 35, QX(10) + 3, 16 + 3, 0x5F9F00
	PEEK 36, QX(10) + 6, 16 + 0, 0x7F7FFF
	PEEK 37, QX(10) + 7, 16 + 2, 0x7F7FFF
	PEEK 38, QX(10) + 7, 32 + 2, 0x000000
	PEEK 39, QX(10) + 6, 32 + 2, 0xFFFFFF
	PEEK 40, QX(10) + 1, 16 + 5, 0x848284
	PEEK 41, QX(10) + 5, 16 + 7, 0x0000FF

	//wrap : texel (x , y) = 0x40 x , 0x40 y , 0x10 ; pixel p of a quad samples texel p - 4
	//s clamp , t repeat
	PEEK 50, 16 + 0, 48 + 1, 0x004010
	PEEK 51, 16 + 10, 48 + 10, 0xC08010
	//s repeat , t mirror (period 8)
	PEEK 52, 48 + 1, 48 + 1, 0x408010
	PEEK 53, 48 + 13, 48 + 10, 0x404010
	//s mirror , t clamp
	PEEK 54, 80 + 10, 48 + 0, 0x400010
	PEEK 55, 80 + 2, 48 + 15, 0x40C010
	PEEK 56, 80 + 5, 48 + 5, 0x404010
	//bilinear : pixel p at texel p/2 + 1/4 , (2 , 2) = 1/4 texel 0 + 3/4 texel 1 both ways ; the coordinate is one
	//1/128 step under that (a wii , docs/hw/GX_RASTER.md) : 1/64 weights 47 and 15 , truncated
	PEEK 57, 112 + 2, 48 + 2, 0x2F2F10
	PEEK 58, 112 + 1, 48 + 0, 0x0F0010
	PEEK 59, 112 + 7, 48 + 7, 0xC0C010

	//mips : level 0 red , 1 green , 2 blue , 3 white ; 8 texels over 8 / 4 / 2 / 1 / 16 pixels
	PEEK 60, 16 + 3, 80 + 3, 0xFF0000
	PEEK 61, 32 + 1, 80 + 1, 0x00FF00
	PEEK 62, 48, 80, 0x0000FF
	PEEK 63, 64, 80, 0xFFFFFF
	PEEK 64, 80 + 7, 80 + 7, 0xFF0000
	PEEK 65, 112 + 4, 80 + 4, 0x00FF00
	PEEK 66, 128 + 1, 80 + 1, 0x00FF00
	PEEK 67, 144 + 1, 80 + 1, 0xFF0000

	//tmem : the preloaded texels , not the ram texture
	PEEK 70, 16 + 3, 112 + 6, 0x63C39C
	PEEK 71, 32 + 7, 112 + 1, 0xE0208F

	//cache : first draw , stale after the cpu write , invalidated
	PEEK 80, 16 + 3, 128 + 2, 0x303030
	PEEK 81, 32 + 3, 128 + 2, 0x303030
	PEEK 82, 48 + 3, 128 + 2, 0xC0C0C0
	//tlut reload
	PEEK 83, 64 + 5, 128 + 1, 0x222222
	PEEK 84, 80 + 5, 128 + 1, 0x404040

	TEST_END

//texture data , generators : yy , xx loop the texels , X/Y are the texel coordinates
	.section .rodata
	.balign 32
//i4 8x8 , one block
t_i4:
	.rept 8
	.byte 0x01, 0x23, 0x45, 0x67
	.endr
	.balign 32
//i8 8x8 , two 8x4 blocks = row major
t_i8:
	.set yy, 0
	.rept 8
	.set xx, 0
	.rept 8
	.byte 0x10 * yy + xx
	.set xx, xx + 1
	.endr
	.set yy, yy + 1
	.endr
	.balign 32
//ia4 8x8 , row major too
t_ia4:
	.set yy, 0
	.rept 8
	.set xx, 0
	.rept 8
	.byte (yy << 4) | xx
	.set xx, xx + 1
	.endr
	.set yy, yy + 1
	.endr

	//8x8 of 16 bit texels in 4x4 blocks (tl tr bl br) , kind : texel value
	.macro B16 kind
	.set by, 0
	.rept 2
	.set bx, 0
	.rept 2
	.set yy, 0
	.rept 4
	.set xx, 0
	.rept 4
	.set X, bx * 4 + xx
	.set Y, by * 4 + yy
	.if \kind == IA8
	.short ((0x80 + Y * 0x10) << 8) | (X * 0x20)
	.elseif \kind == RGB565
	.short ((X * 4) << 11) | ((Y * 8) << 5) | (31 - X * 4)
	.elseif \kind == RGB5A3
	.if X < 4
	.short 0x8000 | ((X * 7) << 10) | ((Y * 4) << 5) | 31
	.else
	.short (Y << 12) | (X << 8) | 0xF0 | Y
	.endif
	.elseif \kind == CI14X2
	.short 0xC000 | (0x1000 + Y * 8 + X)
	.endif
	.set xx, xx + 1
	.endr
	.set yy, yy + 1
	.endr
	.set bx, bx + 1
	.endr
	.set by, by + 1
	.endr
	.endm

	.balign 32
t_ia8:
	B16 IA8
	.balign 32
t_565:
	B16 RGB565
	.balign 32
t_5a3:
	B16 RGB5A3
	.balign 32
t_ci14:
	B16 CI14X2

	//rgba8 , w x w (4 or 8) texels in 64 byte blocks : a r pairs then g b pairs , kind 0 the format quad ,
	//1 the wrap texture
	.macro B32 w, kind
	.set by, 0
	.rept (\w) / 4
	.set bx, 0
	.rept (\w) / 4
	.set i, 0
	.rept 16
	.set X, bx * 4 + (i & 3)
	.set Y, by * 4 + (i >> 2)
	.if \kind == 0
	.short ((0x40 + Y * 0x10) << 8) | (X * 0x20)
	.else
	.short 0xFF00 | (X * 0x40)
	.endif
	.set i, i + 1
	.endr
	.set i, 0
	.rept 16
	.set X, bx * 4 + (i & 3)
	.set Y, by * 4 + (i >> 2)
	.if \kind == 0
	.short ((Y * 0x20) << 8) | (0xFF - X * 0x10)
	.else
	.short ((Y * 0x40) << 8) | 0x10
	.endif
	.set i, i + 1
	.endr
	.set bx, bx + 1
	.endr
	.set by, by + 1
	.endr
	.endm

	.balign 32
t_rgba8:
	B32 8, 0
	.balign 32
t_wrap:
	B32 4, 1

	//solid rgba8 blocks
	.macro SOLID8 n, ar, gb
	.rept \n
	.rept 16
	.short \ar
	.endr
	.rept 16
	.short \gb
	.endr
	.endr
	.endm

	.balign 32
//8x8 rgba8 , levels 8x8 (4 blocks) , 4x4 , 2x2 , 1x1 (a block each)
t_mip:
	SOLID8 4, 0xFFFF, 0x0000
	SOLID8 1, 0xFF00, 0xFF00
	SOLID8 1, 0xFF00, 0x00FF
	SOLID8 1, 0xFFFF, 0xFFFF

	.balign 32
//ci4 8x8 : index x + 8 (y & 1)
t_ci4:
	.rept 4
	.byte 0x01, 0x23, 0x45, 0x67
	.byte 0x89, 0xAB, 0xCD, 0xEF
	.endr
	.balign 32
//ci8 8x8 : index 8y + x
t_ci8:
	.set k, 0
	.rept 64
	.byte k
	.set k, k + 1
	.endr

	.balign 32
//cmpr 8x8 : sub blocks tl tr bl br , 2 rgb565 colors + 4 index rows
t_cmpr:
	.short 0xF800, 0x07E0
	.byte 0x1B, 0x1B, 0x1B, 0x1B
	.short 0x001F, 0xFFFF
	.byte 0x1B, 0x1B, 0x1B, 0x1B
	.short 0x8410, 0x0000
	.byte 0x00, 0x00, 0x00, 0x00
	.short 0xFFFF, 0x001F
	.byte 0x55, 0x55, 0x55, 0x55

	//palettes
	.balign 32
//ia8 , 16 entries : i 0xFF - 0x11 k , a 0x11 k
pal_ia8:
	.set k, 0
	.rept 16
	.short ((k * 0x11) << 8) | (0xFF - k * 0x11)
	.set k, k + 1
	.endr
	.balign 32
//the other ia8 palette : all i 0x40 , a 0xFF
pal_ia8b:
	.rept 16
	.short 0xFF40
	.endr
	.balign 32
//rgb565 , 64 entries
pal_565:
	.set k, 0
	.rept 64
	.short ((k >> 1) << 11) | ((63 - k) << 5) | (k & 31)
	.set k, k + 1
	.endr
	.balign 32
//rgb5a3 , 64 entries (all rgb555)
pal_5a3:
	.set k, 0
	.rept 64
	.short 0x8000 | ((k & 31) << 10) | ((k >> 1) << 5) | 10
	.set k, k + 1
	.endr

//the texture the cpu rewrites , i8 8x4 , 0x30
	.data
	.balign 32
t_cache:
	.rept 32
	.byte 0x30
	.endr
