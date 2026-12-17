//gx xf lighting : directional (far away) lights at known angles , checked by efb peeks
//lit = clamp(ambient + sum atten * diffuse * light color) , color = material * lit (both from the regs here) ,
//diffuse fn clamp/sign/none on n.l , spot attenuation (a0 + a1 cos + a2 cos^2) / (k0 + k1 d + k2 d^2) w/ cos =
//l.dir , specular w/ the half angle (dir words) and k on n.h , a second light in the high mask bits feeding
//channel 1 , a rotating normal matrix
//every light is 10^4 away , so over the [-1 , 1] quads l is constant to < 1e-4 (< 0.03 of a color step)
//no oracle (gc hardware) , the arithmetic is a wii's (docs/hw/GX_RASTER.md) : 12 bit floats cut toward 0 (1/sqrt(1) is
//4095/4096) , a light adds trunc(256 c / 255 f) , color = (sum + (sum >> 7)) material >> 8 . n.l / |l| needs the spot bit
//worked by hand per quad ; each is flat , checked as a grey
//ngc-no-oracle
#include "test.h"
#include "gx.h"
#include "tests/gx_xf.inc"

#define FIFO 0x00400000
#define FIFO_SIZE 0x10000

//channel ctrl : light on , light masks , diffuse fn , attenuation on , spot
#define C_LIGHT 0x2
#define C_L(i) (4 << (i))
#define C_L5 (0x800 << 1)
#define C_DIFF(d) ((d) << 7)
#define C_ATTN 0x200
#define C_SPOT 0x400

	//light i : color , a0-a2 , k0-k2 , position , direction (16 xf words at 0x600 + 16 i)
	.macro LIGHT i, clr, a0, a1, a2, k0, k1, k2, px, py, pz, dx, dy, dz
	GX_XF_N (0x600 + (\i) * 16 + 3), 13
	GX_U32 \clr
	GX_F32 \a0
	GX_F32 \a1
	GX_F32 \a2
	GX_F32 \k0
	GX_F32 \k1
	GX_F32 \k2
	GX_F32 \px
	GX_F32 \py
	GX_F32 \pz
	GX_F32 \dx
	GX_F32 \dy
	GX_F32 \dz
	.endm

	//quad w/ one normal : efb column c (160 px) , row r (120 px)
	.macro LV x, y, nx, ny, nz
	GX_F32 \x
	GX_F32 \y
	GX_F32 0.0
	GX_F32 \nx
	GX_F32 \ny
	GX_F32 \nz
	.endm
	.macro LQX x0, x1, y0, y1, nx, ny, nz
	GX_DRAW GX_QUADS, 0, 4
	LV \x0, \y1, \nx, \ny, \nz
	LV \x1, \y1, \nx, \ny, \nz
	LV \x1, \y0, \nx, \ny, \nz
	LV \x0, \y0, \nx, \ny, \nz
	.endm
	.macro LQY x0, x1, r, nx, ny, nz
	.if \r == 0
	LQX \x0, \x1, 0.5, 1.0, \nx, \ny, \nz
	.elseif \r == 1
	LQX \x0, \x1, 0.0, 0.5, \nx, \ny, \nz
	.elseif \r == 2
	LQX \x0, \x1, -0.5, 0.0, \nx, \ny, \nz
	.else
	LQX \x0, \x1, -1.0, -0.5, \nx, \ny, \nz
	.endif
	.endm
	.macro LQ c, r, nx, ny, nz
	.if \c == 0
	LQY -1.0, -0.5, \r, \nx, \ny, \nz
	.elseif \c == 1
	LQY -0.5, 0.0, \r, \nx, \ny, \nz
	.elseif \c == 2
	LQY 0.0, 0.5, \r, \nx, \ny, \nz
	.else
	LQY 0.5, 1.0, \r, \nx, \ny, \nz
	.endif
	.endm

	//check id : the grey at the center of (c , r) in [lo , hi]
	.macro LCHK id, c, r, lo, hi
	XF_GREY \id, (80 + 160 * \c), (60 + 120 * \r), \lo, \hi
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

	//vertices : pos f32 xyz + normal f32 xyz , direct ; xf : 1 channel , no vertex colors , normals
	GX_CP 0x50, (1 << 9) | (1 << 11)
	GX_CP 0x70, 1 | (4 << 1) | (4 << 10)
	GX_XF 0x1008, (1 << 2)
	GX_XF 0x100A, 0x000000FF
	GX_XF 0x100C, 0xFFFFFFFF
	GX_XF 0x1010, 0
	//light 0 white , 60 degrees off +z toward +y : l = (0 .866 .5)
	LIGHT 0, 0xFFFFFFFF, 1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 8660.254, 5000.0, 0.0, 0.0, 1.0

	//row 0 , diffuse clamp : n.l 0.5 -> 127 -> 126 , 1 -> 255 , 0 -> 0 , 0.3 -> 76 -> 75
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_SPOT | C_DIFF(2)
	LQ 0, 0, 0.0, 0.0, 1.0
	LQ 1, 0, 0.0, 0.8660254, 0.5
	LQ 2, 0, 0.0, -0.5, 0.8660254
	LQ 3, 0, 0.8, 0.0, 0.6
	//row 1 , ambient 128 : sign w/ n.l -0.5 -> 128 - 127 = 1 -> 0 ; n.l 0.5 -> 255 (clamped) ; clamp w/ n.l -0.5 -> 128 ;
	//none -> 255
	GX_XF 0x100A, 0x808080FF
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_SPOT | C_DIFF(1)
	LQ 0, 1, 0.0, -0.8660254, 0.5
	LQ 1, 1, 0.0, 0.0, 1.0
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_SPOT | C_DIFF(2)
	LQ 2, 1, 0.0, -0.8660254, 0.5
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_SPOT | C_DIFF(0)
	LQ 3, 1, 0.0, -0.8660254, 0.5
	GX_XF 0x100A, 0x000000FF
	XF_DONE
	CHECK 2, r3, 1
	LCHK 3, 0, 0, 126, 126
	LCHK 4, 1, 0, 255, 255
	LCHK 5, 2, 0, 0, 0
	LCHK 6, 3, 0, 75, 75
	LCHK 7, 0, 1, 0, 0
	LCHK 8, 1, 1, 255, 255
	LCHK 9, 2, 1, 128, 128
	LCHK 10, 3, 1, 255, 255

	//row 2 , light 1 straight above : spot (dir (0 .6 .8) , cos 0.8) a (0 1 0) k (1 0 0) -> 204 ;
	//distance a (0.25 0 0) k (0 0.00005 0) at 10^4 -> 0.5 -> 127 or 128 -> 126 or 128 ; specular half angle (0 .6 .8) ,
	//n.h 0.8 , a (0 0 1) -> 0.64 -> 163.2 ; k (0.5 0.5 0) -> 0.64 / 0.9 -> a step under 182 -> 181
	LIGHT 1, 0xFFFFFFFF, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 10000.0, 0.0, 0.6, 0.8
	GX_XF 0x100E, C_LIGHT | C_L(1) | C_ATTN | C_SPOT
	LQ 0, 2, 0.0, 0.0, 1.0
	LIGHT 1, 0xFFFFFFFF, 0.25, 0.0, 0.0, 0.0, 0.00005, 0.0, 0.0, 0.0, 10000.0, 0.0, 0.6, 0.8
	LQ 1, 2, 0.0, 0.0, 1.0
	LIGHT 1, 0xFFFFFFFF, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 10000.0, 0.0, 0.6, 0.8
	GX_XF 0x100E, C_LIGHT | C_L(1) | C_ATTN
	LQ 2, 2, 0.0, 0.0, 1.0
	LIGHT 1, 0xFFFFFFFF, 0.0, 0.0, 1.0, 0.5, 0.5, 0.0, 0.0, 0.0, 10000.0, 0.0, 0.6, 0.8
	LQ 3, 2, 0.0, 0.0, 1.0
	XF_DONE
	LCHK 11, 0, 2, 204, 204
	LCHK 12, 1, 2, 128, 128
	LCHK 13, 2, 2, 163, 163
	LCHK 14, 3, 2, 181, 181

	//row 3 : channel 1 (2 channels , tev rasterized color 1) w/ light 5 (0x40 grey , above) -> 64 -> 63 ; lights
	//0 + 5 summed on channel 0 (n.l 0.5 + 1) -> 127 + 64 = 191 -> 191 ; normal matrix 0 rotating +z to +y : n.l 0.866
	//-> 221 ; light 5 alone through the rotated normal (n.l 0) -> 0
	LIGHT 5, 0x40404040, 1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 10000.0, 0.0, 0.0, 1.0
	GX_BP 0x00, (2 << 4)
	GX_BP 0x28, (1 << 7)
	GX_XF 0x1009, 2
	GX_XF 0x100A + 1, 0x000000FF
	GX_XF 0x100C + 1, 0xFFFFFFFF
	GX_XF 0x100E + 1, C_LIGHT | C_L5 | C_SPOT | C_DIFF(2)
	GX_XF 0x1010 + 1, 0
	LQ 0, 3, 0.0, 0.0, 1.0
	GX_BP 0x00, (1 << 4)
	GX_BP 0x28, 0
	GX_XF 0x1009, 1
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_L5 | C_SPOT | C_DIFF(2)
	LQ 1, 3, 0.0, 0.0, 1.0
	GX_XF_N 0x400, 9
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -1.0
	GX_F32 0.0
	GX_XF 0x100E, C_LIGHT | C_L(0) | C_SPOT | C_DIFF(2)
	LQ 2, 3, 0.0, 0.0, 1.0
	GX_XF 0x100E, C_LIGHT | C_L5 | C_SPOT | C_DIFF(2)
	LQ 3, 3, 0.0, 0.0, 1.0
	XF_DONE
	LCHK 15, 0, 3, 63, 63
	LCHK 16, 1, 3, 191, 191
	LCHK 17, 2, 3, 221, 221
	LCHK 18, 3, 3, 0, 0
	TEST_END
