//gx raster/pe/efb hw-tests : shared setup (gx_raster_*.S , gx_efb_*.S , gx_copy_*.S) , include after gx.h
//register use : r30 the pipe (gx.h) , the check macros clobber r3-r8 + r9
//sources : public bp/xf/cp register descriptions (yagcd) , the gx copy/fog/blend descriptions
//
//vertex positions are efb pixels : orthographic x/1024 , y/1024 , viewport scale 1024 , offset 342 (the su
//bias) , so window x = x + 342 exactly (powers of two) ; z : clip z = z / 2^24 , viewport z scale and offset
//2^24 , window z = z rcp(1) + 2^24 . the xf's 1 / 1.0 is 1 - 2^-24 and it truncates (a wii , docs/hw/GX_RASTER.md) :
//a vertex z of Z - 2^24 lands on Z for -2^23 and -1 , on Z + 1 for the others used here

	//tev stage s : d = rasterized color / alpha , a b c zero , add , clamp , to prev
	.macro R_TEV_PASS s
	GX_BP 0xC0 + (\s) * 2, 0x08FFFA
	GX_BP 0xC1 + (\s) * 2, 0x08FFD0
	.endm

	//vcd/vat 0 pos xyz f32 + clr0 rgba8 direct ; xf : pos matrix 0 identity , 1 color from the vertex , no
	//lighting , no texgens , the viewport/projection above ; bp : 1 color , 1 tev stage passing the color ,
	//no texture , identity swap tables , alpha test always , z off , blend off w/ color + alpha update , rgb8_z24 ,
	//late z , both field lines , scissor the 640x528 efb , no scissor offset (171 = 342 / 2) , fog off ,
	//copy filter 0 0 21 22 21 0 0 (one line , weight 64/64)
	.macro R_SETUP
	GX_CP 0x50, (1 << 9) | (1 << 13)
	GX_CP 0x60, 0
	GX_CP 0x70, 1 | (4 << 1) | (1 << 13) | (5 << 14)
	GX_CP 0x30, 0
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
	GX_XF 0x1012, 0
	GX_XF 0x103F, 0
	GX_XF_N 0x101A, 6
	GX_F32 1024.0
	GX_F32 1024.0
	GX_F32 16777216.0
	GX_F32 342.0
	GX_F32 342.0
	GX_F32 16777216.0
	GX_XF_N 0x1020, 7
	GX_F32 0.0009765625
	GX_F32 0.0
	GX_F32 0.0009765625
	GX_F32 0.0
	GX_F32 5.9604644775390625e-08
	GX_F32 0.0
	GX_U32 1
	GX_BP 0x00, (1 << 4)
	GX_BP 0x10, 0
	GX_BP 0x28, 0
	R_TEV_PASS 0
	.irp i, 0, 2, 4, 6
	GX_BP 0xF6 + \i, 0x4
	GX_BP 0xF7 + \i, 0xE
	.endr
	GX_BP 0xF3, 0x3F0000
	GX_BP 0xF5, 0
	GX_BP 0x40, 0
	GX_BP 0x41, 0x18
	GX_BP 0x42, 0
	GX_BP 0x43, 0
	GX_BP 0x44, 3
	GX_BP 0x20, 342 | (342 << 12)
	GX_BP 0x21, (342 + 527) | ((342 + 639) << 12)
	GX_BP 0x59, 171 | (171 << 10)
	GX_BP 0x22, 0
	GX_BP 0xE8, 0
	GX_BP 0xF1, 0
	GX_BP 0x53, (21 << 12) | (22 << 18)
	GX_BP 0x54, 21
	.endm

	.macro R_V x, y, z, rgba
	GX_F32 \x
	GX_F32 \y
	GX_F32 \z
	GX_U32 \rgba
	.endm

	//rect [x0 , x1) x [y0 , y1) (efb pixels) at vertex z
	.macro R_RECT x0, y0, x1, y1, z, rgba
	GX_DRAW GX_QUADS, 0, 4
	R_V \x0, \y0, \z, \rgba
	R_V \x1, \y0, \z, \rgba
	R_V \x1, \y1, \z, \rgba
	R_V \x0, \y1, \z, \rgba
	.endm

	//everything so far done (draw done + wait , r3 = 1 if it came)
	.macro R_DONE
	GX_DRAW_DONE
	GX_WAIT_FINISH
	.endm

	//r9 <- efb color word (x , y) , the alpha byte as the pe alpha read mode says
	.macro R_PEEKW x, y
	LI32 r9, GX_EFB + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	.endm

	//check id : efb (x , y) r g b == val
	.macro R_PIX id, x, y, val
	R_PEEKW \x, \y
	clrlwi r9, r9, 8
	CHECK \id, r9, \val
	.endm

	//check id : efb (x , y) a r g b == val
	.macro R_PIXA id, x, y, val
	R_PEEKW \x, \y
	CHECK \id, r9, \val
	.endm

	//check id : z (x , y) == val , read raw (pe 0x08 bit 2 for the read , measured on a wii)
	.macro R_Z id, x, y, val
	LI32 r8, GX_PE_REGS
	lhz r7, 0x08(r8)
	ori r6, r7, 4
	sth r6, 0x08(r8)
	LI32 r9, GX_EFB_Z + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	sth r7, 0x08(r8)
	CHECK \id, r9, \val
	.endm

	//check id : the z word w/ pe 0x08 = 0 (0x3F800000 | z >> 1 , measured on a wii) == val , pe 0x08 put back
	.macro R_ZF id, x, y, val
	LI32 r8, GX_PE_REGS
	lhz r7, 0x08(r8)
	li r6, 0
	sth r6, 0x08(r8)
	LI32 r9, GX_EFB_Z + ((\x) << 2) + ((\y) << 12)
	lwz r9, 0(r9)
	sth r7, 0x08(r8)
	CHECK \id, r9, \val
	.endm

	//check id : u32 / u16 / u8 at physical pa (uncached) == val
	.macro R_RAM32 id, pa, val
	LI32 r9, 0xC0000000 | (\pa)
	lwz r9, 0(r9)
	CHECK \id, r9, \val
	.endm
	.macro R_RAM16 id, pa, val
	LI32 r9, 0xC0000000 | (\pa)
	lhz r9, 0(r9)
	CHECK \id, r9, \val
	.endm
	.macro R_RAM8 id, pa, val
	LI32 r9, 0xC0000000 | (\pa)
	lbz r9, 0(r9)
	CHECK \id, r9, \val
	.endm

	//pe alpha read mode (pe 0x08) : 0 reads 0x00 , 1 0xFF , 2 the pixel's
	.macro R_ALPHA_READ m
	LI32 r9, GX_PE_REGS
	li r8, (\m) | 4
	sth r8, 0x08(r9)
	.endm
