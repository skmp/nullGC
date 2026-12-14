//ipl rom fonts over exi : read like the sdk does (ch0 dev1 , 0x100 byte dma reads , 8 mhz) ,
//the yay0 container checked , the ansi font decoded and its header + layout checked
//no oracle (gc hardware) , format from public descriptions (yagcd , tools/iplfont/README.md) :
//  0x1AFF00 sjis font (0x4D000 bytes of rom) , 0x1FCF00 ansi font (0x3000 bytes) , both yay0
//  yay0 : 'Yay0' , decoded size , link stream offset , chunk stream offset , mask words from 0x10
//  decoded : a 0x30 byte header (big endian) , the width table , 2 bit sheets in the i4 tile order
//real hardware notes : the console's own fonts are read there , 1-2 , 4 , 22 , 24 should hold ,
//the decoded sizes (3 , 23) , the decoder's count (5) and the header/layout values (6-21) are
//those of nullGC's fonts
//ngc-no-oracle
#include "test.h"

#define EXI0 0xCC006800
#define CSR 0x00
#define MAR 0x04
#define LEN 0x08
#define CR 0x0C
#define DATA 0x10
#define CLK8 0x30
#define CS1 0x100
#define CR_W4 0x35	//start , write , 4 bytes
#define CR_DMAR 0x03	//start , dma , read
#define ROM_SJIS 0x1AFF00
#define ROM_ANSI 0x1FCF00
#define ANSI_LEN 0x3000
#define ANSI_DEC 0x10120	//0x120 header + width table , 0x10000 of 2 bit sheet
#define SJIS_DEC 0x90F00	//0xF00 header + width table , 9 sheets

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, EXI0

	//ansi : the whole region
	LI32 r3, ROM_ANSI
	LI32 r4, rom_buf
	li r5, ANSI_LEN
	bl rom_read
	LI32 r20, rom_buf
	lwz r9, 0(r20)
	CHECK 1, r9, 0x59617930
	//link stream after the masks , chunks after the links , all inside
	lwz r10, 8(r20)
	lwz r11, 12(r20)
	li r9, 0
	cmplwi r10, 16
	blt 1f
	cmplw r10, r11
	bge 1f
	cmplwi r11, ANSI_LEN
	bge 1f
	li r9, 1
1:	CHECK 2, r9, 1
	lwz r9, 4(r20)
	CHECK 3, r9, ANSI_DEC
	//mask stream in whole words
	andi. r9, r10, 3
	CHECK 4, r9, 0

	//decode
	mr r3, r20
	LI32 r4, font_buf
	bl yay0_dec
	CHECK 5, r3, ANSI_DEC
	LI32 r21, font_buf
	lhz r9, 0x00(r21)
	CHECK 6, r9, 0	//type
	lhz r9, 0x02(r21)
	CHECK 7, r9, 0x20	//first char
	lhz r9, 0x04(r21)
	CHECK 8, r9, 0xFF	//last char
	lhz r9, 0x10(r21)
	CHECK 9, r9, 24	//cell w
	lhz r9, 0x12(r21)
	CHECK 10, r9, 24	//cell h
	lwz r9, 0x14(r21)
	CHECK 11, r9, 0x20000	//sheet size (i4 bytes)
	lhz r9, 0x18(r21)
	CHECK 12, r9, 0	//sheet format , gx i4
	lhz r9, 0x1A(r21)
	CHECK 13, r9, 21	//columns
	lhz r9, 0x1C(r21)
	CHECK 14, r9, 21	//rows
	lhz r9, 0x1E(r21)
	lhz r10, 0x20(r21)
	slwi r9, r9, 16
	or r9, r9, r10
	CHECK 15, r9, (512 << 16) | 512	//sheet w , h
	lhz r9, 0x22(r21)
	CHECK 16, r9, 0x30	//width table
	lwz r9, 0x24(r21)
	CHECK 17, r9, 0x120	//sheet image
	lwz r9, 0x28(r21)
	CHECK 18, r9, 0x20000	//all sheets , i4 bytes
	//'A' (glyph 0x21) : a width , some ink in its cell (row 1 , column 12 : tiles 3-5 , 36-38)
	lbz r9, 0x30 + 0x21(r21)
	li r10, 0
	cmplwi r9, 0
	beq 3f
	cmplwi r9, 24
	bgt 3f
	li r10, 1
3:	CHECK 19, r10, 1
	addi r3, r21, 0x120
	li r4, 3
	li r5, 36
	bl cell_or
	li r9, 0
	cmplwi r3, 0
	beq 4f
	li r9, 1
4:	CHECK 20, r9, 1
	//' ' (glyph 0 , tiles 0-2 , 0-2) : none
	addi r3, r21, 0x120
	li r4, 0
	li r5, 0
	bl cell_or
	CHECK 21, r3, 0

	//sjis : the container header
	LI32 r3, ROM_SJIS
	LI32 r4, rom_buf
	li r5, 0x100
	bl rom_read
	lwz r9, 0(r20)
	CHECK 22, r9, 0x59617930
	lwz r9, 4(r20)
	CHECK 23, r9, SJIS_DEC
	lwz r10, 8(r20)
	lwz r11, 12(r20)
	li r9, 0
	cmplwi r10, 16
	blt 5f
	cmplw r10, r11
	bge 5f
	LI32 r12, 0x4D000
	cmplw r11, r12
	bge 5f
	li r9, 1
5:	CHECK 24, r9, 1

	TEST_END

//r3 rom address , r4 buffer (32 byte aligned) , r5 length (0x100 multiple)
//0x100 bytes a dma like the sdk , the buffer lines flushed before , invalidated after
//clobbers r0 r3-r6
rom_read:
	li r0, CLK8 | CS1
	stw r0, CSR(r31)
	slwi r6, r3, 6
	stw r6, DATA(r31)
	li r0, CR_W4
	stw r0, CR(r31)
1:	lwz r0, CR(r31)
	andi. r0, r0, 1
	bne 1b
	li r6, 0
2:	dcbf r6, r4
	addi r6, r6, 32
	cmpwi r6, 0x100
	blt 2b
	sync
	clrlwi r0, r4, 3
	stw r0, MAR(r31)
	li r0, 0x100
	stw r0, LEN(r31)
	li r0, CR_DMAR
	stw r0, CR(r31)
3:	lwz r0, CR(r31)
	andi. r0, r0, 1
	bne 3b
	li r0, CLK8
	stw r0, CSR(r31)
	li r6, 0
4:	dcbi r6, r4
	addi r6, r6, 32
	cmpwi r6, 0x100
	blt 4b
	sync
	addi r3, r3, 0x100
	addi r4, r4, 0x100
	addic. r5, r5, -0x100
	bgt rom_read
	blr

//yay0 : r3 source , r4 destination , r3 = bytes out
//mask bit 1 : a chunk byte , 0 : a link (distance & 0xFFF + 1 , length >> 12 + 2 or the next chunk byte + 18)
//clobbers r0 r5-r12 ctr xer[ca] (addic : addi w/ r0 would read 0)
yay0_dec:
	lwz r5, 4(r3)
	lwz r6, 8(r3)
	lwz r7, 12(r3)
	add r6, r6, r3
	add r7, r7, r3
	addi r8, r3, 16
	li r9, 0
	li r10, 0
1:	cmplw r9, r5
	bge 9f
	cmpwi r10, 0
	bne 2f
	lwz r11, 0(r8)
	addi r8, r8, 4
	li r10, 32
2:	addi r10, r10, -1
	andis. r0, r11, 0x8000
	slwi r11, r11, 1
	beq 3f
	lbz r0, 0(r7)
	addi r7, r7, 1
	stbx r0, r4, r9
	addi r9, r9, 1
	b 1b
3:	lhz r12, 0(r6)
	addi r6, r6, 2
	srwi r0, r12, 12
	clrlwi r12, r12, 20
	cmpwi r0, 0
	bne 4f
	lbz r0, 0(r7)
	addi r7, r7, 1
	addic r0, r0, 16
4:	addic r0, r0, 2
	subf r12, r12, r9
	addi r12, r12, -1
	mtctr r0
5:	lbzx r0, r4, r12
	stbx r0, r4, r9
	addi r12, r12, 1
	addi r9, r9, 1
	bdnz 5b
	b 1b
9:	mr r3, r9
	blr

//r3 2 bit sheet , r4 first tile row , r5 first tile column : the or of the 3x3 tiles (one cell) ,
//tiles 16 bytes , 64 a row (512 pixels) , clobbers r0 r6-r8 ctr
cell_or:
	slwi r4, r4, 10
	slwi r5, r5, 4
	add r3, r3, r4
	add r3, r3, r5
	li r6, 0
	li r7, 3
1:	li r0, 3 * 16
	mtctr r0
	mr r8, r3
2:	lbz r0, 0(r8)
	or r6, r6, r0
	addi r8, r8, 1
	bdnz 2b
	addi r3, r3, 64 * 16
	addic. r7, r7, -1
	bne 1b
	mr r3, r6
	blr

	.section .bss
	.balign 32
rom_buf:
	.space ANSI_LEN
	.balign 32
font_buf:
	.space ANSI_DEC + 0x20
