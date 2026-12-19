//gx xf hw-tests : shared macros (gx_xf_*.S , gx_light_*.S) , include after gx.h
//register use : r30 the pipe (gx.h) , r8 temp , the peek macros clobber r3-r8 + r9 like the CHECK macros
//sources : public bp/xf/cp register descriptions (yagcd)

#define XF_R24 16777215.0	//2^24 - 1 , window z range

	//pixel pipeline : 1 color channel , 1 tev stage passing the rasterized color 0 (rgb + a) , no textures ,
	//no indirect , z off , blend off w/ color + alpha update , both field lines written , alpha test always/always , rgb8_z24 ,
	//scissor = the 640x528 efb (+342 bias) , no scissor offset (171 = 342/2) , swap table 0 = r g b a ,
	//lines/points 0 wide , cull none
	.macro XF_PIPE
	GX_BP 0x00, (1 << 4)
	GX_BP 0x10, 0
	GX_BP 0x28, 0
	GX_BP 0xC0, 0x08FFFA
	GX_BP 0xC1, 0x08FFD0
	GX_BP 0xF6, 0x4
	GX_BP 0xF7, 0xE
	GX_BP 0xF3, 0x3F0000
	GX_BP 0x40, 0
	GX_BP 0x41, 0x18
	GX_BP 0x43, 0
	GX_BP 0x44, 3
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 527) | ((342 + 639) << 12)
	GX_BP 0x59, 171 | (171 << 10)
	GX_BP 0x22, 0
	.endm

	//xf : viewport 640x480 at (x0 , 0) w/ z 0..1 of 24 bits , i.e. scale (320 -240 R24) , offset
	//(ox = 342 + x0 + 320 , 342 + 240 , R24) , ox as a float literal
	.macro XF_VIEWPORT ox
	GX_XF_N 0x101A, 6
	GX_F32 320.0
	GX_F32 -240.0
	GX_F32 XF_R24
	GX_F32 \ox
	GX_F32 582.0
	GX_F32 XF_R24
	.endm

	//orthographic identity , z' = z - 0.5 (clip z is -w .. 0)
	.macro XF_ORTHO
	GX_XF_N 0x1020, 7
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 -0.5
	GX_U32 1
	.endm

	//perspective w/ x/y unscaled , near 1 far 3 : z' = -n/(f-n) z - fn/(f-n) , w' = -z
	.macro XF_PERSP
	GX_XF_N 0x1020, 7
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 -0.5
	GX_F32 -1.5
	GX_U32 0
	.endm

	//pos matrix row idx (12 words) : identity + translation
	.macro XF_MTX_T idx, tx, ty, tz
	GX_XF_N ((\idx) * 4), 12
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 \tx
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 \ty
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 \tz
	.endm

	//normal matrix for pos matrix idx : identity
	.macro XF_NMTX_I idx
	GX_XF_N (0x400 + ((\idx) & 31) * 3), 9
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 0.0
	GX_F32 1.0
	.endm

	//vertex : pos f32 xyz , clr0 rgba8 (vcd/vat XF_FMT_PC)
	.macro XF_V x, y, z, rgba
	GX_F32 \x
	GX_F32 \y
	GX_F32 \z
	GX_U32 \rgba
	.endm

	//vcd + vat 0 : pos f32 xyz direct , clr0 rgba8888 direct (pn : + the pos/nrm matrix index byte)
	//the nop : a vat a write right before a draw lands after it (measured , docs/hw/GX_CP.md)
	.macro XF_FMT_PC pn
	GX_CP 0x50, (\pn) | (1 << 9) | (1 << 13)
	GX_CP 0x60, 0
	GX_CP 0x70, 1 | (4 << 1) | (1 << 13) | (5 << 14)
	GX_NOP
	.endm

	//xf state for vertex colors : 1 channel , material + alpha from the vertex , no lighting , no texgens ,
	//pos/nrm matrix 0 identity
	.macro XF_BASE
	GX_XF 0x1008, 1
	GX_XF 0x1009, 1
	GX_XF 0x100E, 1
	GX_XF 0x1010, 1
	GX_XF 0x103F, 0
	GX_XF 0x1012, 0
	GX_XF 0x1018, 0
	XF_MTX_T 0, 0.0, 0.0, 0.0
	XF_NMTX_I 0
	.endm

	//ndc rect quad x0..x1 , y0..y1 (y up) at z , clockwise on screen (tl tr br bl)
	.macro XF_QUAD x0, y0, x1, y1, z, rgba
	GX_DRAW GX_QUADS, 0, 4
	XF_V \x0, \y1, \z, \rgba
	XF_V \x1, \y1, \z, \rgba
	XF_V \x1, \y0, \z, \rgba
	XF_V \x0, \y0, \z, \rgba
	.endm

	//the whole efb black (ortho , vertex colors) , then everything drawn so far is done
	.macro XF_CLEAR
	XF_QUAD -1.2, -1.3, 1.2, 1.3, 0.0, 0x000000FF
	XF_DONE
	.endm

	//draw done + wait (r3 = 1 if it came)
	.macro XF_DONE
	GX_DRAW_DONE
	GX_WAIT_FINISH
	.endm

	//r9 <- efb color (x , y) w/o the alpha byte (r g b)
	.macro XF_PEEK x, y
	LI32 r9, GX_EFB + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	clrlwi r9, r9, 8
	.endm

	//check id : efb (x , y) rgb == val
	.macro XF_PIX id, x, y, val
	XF_PEEK \x, \y
	CHECK \id, r9, \val
	.endm

	//check id : efb (x , y) red in [lo , hi] and r == g == b (1 if so , else the rgb read)
	.macro XF_GREY id, x, y, lo, hi
	XF_PEEK \x, \y
	srwi r10, r9, 16
	rlwinm r11, r9, 24, 24, 31
	clrlwi r12, r9, 24
	li r3, 1
	cmpw r10, r11
	bne 1f
	cmpw r10, r12
	bne 1f
	cmplwi r10, \lo
	blt 1f
	cmplwi r10, \hi
	ble 2f
1:	mr r3, r9
2:	mr r9, r3
	CHECK \id, r9, 1
	.endm
