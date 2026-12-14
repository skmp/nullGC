//bc/bclr/bcctr , every valid bo form (y hint set and clear) x cr bit x ctr 0/1/2
//lk forms : lr is set to the next address taken or not , bclrl jumps to the old lr
//generated , expected values from the bo rules in the ppc programming environments manual
//(ctr decremented whenever bo[2]=0 , then ctr_ok && cond_ok) , qemu-ppc -cpu 750 agrees
//bcctr w/ bo[2]=0 is an invalid form , not tested
#include "test.h"

	TEST_BEGIN

	//bc
	//bo 0 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 0, 22, Lc1
	li r10, 1
Lc1:	mfctr r11
	CHECK 1, r10, 0
	CHECK 2, r11, 0xFFFFFFFF
	//bo 0 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 0, 22, Lc2
	li r10, 1
Lc2:	mfctr r11
	CHECK 3, r10, 1
	CHECK 4, r11, 0x0
	//bo 0 cr 0 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 0, 22, Lc3
	li r10, 1
Lc3:	mfctr r11
	CHECK 5, r10, 0
	CHECK 6, r11, 0x1
	//bo 0 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 0, 22, Lc4
	li r10, 1
Lc4:	mfctr r11
	CHECK 7, r10, 1
	CHECK 8, r11, 0xFFFFFFFF
	//bo 0 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 0, 22, Lc5
	li r10, 1
Lc5:	mfctr r11
	CHECK 9, r10, 1
	CHECK 10, r11, 0x0
	//bo 0 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 0, 22, Lc6
	li r10, 1
Lc6:	mfctr r11
	CHECK 11, r10, 1
	CHECK 12, r11, 0x1
	//bo 1 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 1, 22, Lc7
	li r10, 1
Lc7:	mfctr r11
	CHECK 13, r10, 0
	CHECK 14, r11, 0xFFFFFFFF
	//bo 1 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 1, 22, Lc8
	li r10, 1
Lc8:	mfctr r11
	CHECK 15, r10, 1
	CHECK 16, r11, 0x0
	//bo 1 cr 0 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 1, 22, Lc9
	li r10, 1
Lc9:	mfctr r11
	CHECK 17, r10, 0
	CHECK 18, r11, 0x1
	//bo 1 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 1, 22, Lc10
	li r10, 1
Lc10:	mfctr r11
	CHECK 19, r10, 1
	CHECK 20, r11, 0xFFFFFFFF
	//bo 1 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 1, 22, Lc11
	li r10, 1
Lc11:	mfctr r11
	CHECK 21, r10, 1
	CHECK 22, r11, 0x0
	//bo 1 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 1, 22, Lc12
	li r10, 1
Lc12:	mfctr r11
	CHECK 23, r10, 1
	CHECK 24, r11, 0x1
	//bo 2 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 2, 22, Lc13
	li r10, 1
Lc13:	mfctr r11
	CHECK 25, r10, 1
	CHECK 26, r11, 0xFFFFFFFF
	//bo 2 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 2, 22, Lc14
	li r10, 1
Lc14:	mfctr r11
	CHECK 27, r10, 0
	CHECK 28, r11, 0x0
	//bo 2 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 2, 22, Lc15
	li r10, 1
Lc15:	mfctr r11
	CHECK 29, r10, 1
	CHECK 30, r11, 0x1
	//bo 2 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 2, 22, Lc16
	li r10, 1
Lc16:	mfctr r11
	CHECK 31, r10, 1
	CHECK 32, r11, 0xFFFFFFFF
	//bo 2 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 2, 22, Lc17
	li r10, 1
Lc17:	mfctr r11
	CHECK 33, r10, 1
	CHECK 34, r11, 0x0
	//bo 2 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 2, 22, Lc18
	li r10, 1
Lc18:	mfctr r11
	CHECK 35, r10, 1
	CHECK 36, r11, 0x1
	//bo 3 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 3, 22, Lc19
	li r10, 1
Lc19:	mfctr r11
	CHECK 37, r10, 1
	CHECK 38, r11, 0xFFFFFFFF
	//bo 3 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 3, 22, Lc20
	li r10, 1
Lc20:	mfctr r11
	CHECK 39, r10, 0
	CHECK 40, r11, 0x0
	//bo 3 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 3, 22, Lc21
	li r10, 1
Lc21:	mfctr r11
	CHECK 41, r10, 1
	CHECK 42, r11, 0x1
	//bo 3 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 3, 22, Lc22
	li r10, 1
Lc22:	mfctr r11
	CHECK 43, r10, 1
	CHECK 44, r11, 0xFFFFFFFF
	//bo 3 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 3, 22, Lc23
	li r10, 1
Lc23:	mfctr r11
	CHECK 45, r10, 1
	CHECK 46, r11, 0x0
	//bo 3 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 3, 22, Lc24
	li r10, 1
Lc24:	mfctr r11
	CHECK 47, r10, 1
	CHECK 48, r11, 0x1
	//bo 8 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 8, 22, Lc25
	li r10, 1
Lc25:	mfctr r11
	CHECK 49, r10, 1
	CHECK 50, r11, 0xFFFFFFFF
	//bo 8 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 8, 22, Lc26
	li r10, 1
Lc26:	mfctr r11
	CHECK 51, r10, 1
	CHECK 52, r11, 0x0
	//bo 8 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 8, 22, Lc27
	li r10, 1
Lc27:	mfctr r11
	CHECK 53, r10, 1
	CHECK 54, r11, 0x1
	//bo 8 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 8, 22, Lc28
	li r10, 1
Lc28:	mfctr r11
	CHECK 55, r10, 0
	CHECK 56, r11, 0xFFFFFFFF
	//bo 8 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 8, 22, Lc29
	li r10, 1
Lc29:	mfctr r11
	CHECK 57, r10, 1
	CHECK 58, r11, 0x0
	//bo 8 cr 1 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 8, 22, Lc30
	li r10, 1
Lc30:	mfctr r11
	CHECK 59, r10, 0
	CHECK 60, r11, 0x1
	//bo 9 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 9, 22, Lc31
	li r10, 1
Lc31:	mfctr r11
	CHECK 61, r10, 1
	CHECK 62, r11, 0xFFFFFFFF
	//bo 9 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 9, 22, Lc32
	li r10, 1
Lc32:	mfctr r11
	CHECK 63, r10, 1
	CHECK 64, r11, 0x0
	//bo 9 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 9, 22, Lc33
	li r10, 1
Lc33:	mfctr r11
	CHECK 65, r10, 1
	CHECK 66, r11, 0x1
	//bo 9 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 9, 22, Lc34
	li r10, 1
Lc34:	mfctr r11
	CHECK 67, r10, 0
	CHECK 68, r11, 0xFFFFFFFF
	//bo 9 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 9, 22, Lc35
	li r10, 1
Lc35:	mfctr r11
	CHECK 69, r10, 1
	CHECK 70, r11, 0x0
	//bo 9 cr 1 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 9, 22, Lc36
	li r10, 1
Lc36:	mfctr r11
	CHECK 71, r10, 0
	CHECK 72, r11, 0x1
	//bo 10 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 10, 22, Lc37
	li r10, 1
Lc37:	mfctr r11
	CHECK 73, r10, 1
	CHECK 74, r11, 0xFFFFFFFF
	//bo 10 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 10, 22, Lc38
	li r10, 1
Lc38:	mfctr r11
	CHECK 75, r10, 1
	CHECK 76, r11, 0x0
	//bo 10 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 10, 22, Lc39
	li r10, 1
Lc39:	mfctr r11
	CHECK 77, r10, 1
	CHECK 78, r11, 0x1
	//bo 10 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 10, 22, Lc40
	li r10, 1
Lc40:	mfctr r11
	CHECK 79, r10, 1
	CHECK 80, r11, 0xFFFFFFFF
	//bo 10 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 10, 22, Lc41
	li r10, 1
Lc41:	mfctr r11
	CHECK 81, r10, 0
	CHECK 82, r11, 0x0
	//bo 10 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 10, 22, Lc42
	li r10, 1
Lc42:	mfctr r11
	CHECK 83, r10, 1
	CHECK 84, r11, 0x1
	//bo 11 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 11, 22, Lc43
	li r10, 1
Lc43:	mfctr r11
	CHECK 85, r10, 1
	CHECK 86, r11, 0xFFFFFFFF
	//bo 11 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 11, 22, Lc44
	li r10, 1
Lc44:	mfctr r11
	CHECK 87, r10, 1
	CHECK 88, r11, 0x0
	//bo 11 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 11, 22, Lc45
	li r10, 1
Lc45:	mfctr r11
	CHECK 89, r10, 1
	CHECK 90, r11, 0x1
	//bo 11 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 11, 22, Lc46
	li r10, 1
Lc46:	mfctr r11
	CHECK 91, r10, 1
	CHECK 92, r11, 0xFFFFFFFF
	//bo 11 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 11, 22, Lc47
	li r10, 1
Lc47:	mfctr r11
	CHECK 93, r10, 0
	CHECK 94, r11, 0x0
	//bo 11 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 11, 22, Lc48
	li r10, 1
Lc48:	mfctr r11
	CHECK 95, r10, 1
	CHECK 96, r11, 0x1
	//bo 16 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 16, 22, Lc49
	li r10, 1
Lc49:	mfctr r11
	CHECK 97, r10, 0
	CHECK 98, r11, 0xFFFFFFFF
	//bo 16 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 16, 22, Lc50
	li r10, 1
Lc50:	mfctr r11
	CHECK 99, r10, 1
	CHECK 100, r11, 0x0
	//bo 16 cr 0 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 16, 22, Lc51
	li r10, 1
Lc51:	mfctr r11
	CHECK 101, r10, 0
	CHECK 102, r11, 0x1
	//bo 16 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 16, 22, Lc52
	li r10, 1
Lc52:	mfctr r11
	CHECK 103, r10, 0
	CHECK 104, r11, 0xFFFFFFFF
	//bo 16 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 16, 22, Lc53
	li r10, 1
Lc53:	mfctr r11
	CHECK 105, r10, 1
	CHECK 106, r11, 0x0
	//bo 16 cr 1 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 16, 22, Lc54
	li r10, 1
Lc54:	mfctr r11
	CHECK 107, r10, 0
	CHECK 108, r11, 0x1
	//bo 17 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 17, 22, Lc55
	li r10, 1
Lc55:	mfctr r11
	CHECK 109, r10, 0
	CHECK 110, r11, 0xFFFFFFFF
	//bo 17 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 17, 22, Lc56
	li r10, 1
Lc56:	mfctr r11
	CHECK 111, r10, 1
	CHECK 112, r11, 0x0
	//bo 17 cr 0 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 17, 22, Lc57
	li r10, 1
Lc57:	mfctr r11
	CHECK 113, r10, 0
	CHECK 114, r11, 0x1
	//bo 17 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 17, 22, Lc58
	li r10, 1
Lc58:	mfctr r11
	CHECK 115, r10, 0
	CHECK 116, r11, 0xFFFFFFFF
	//bo 17 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 17, 22, Lc59
	li r10, 1
Lc59:	mfctr r11
	CHECK 117, r10, 1
	CHECK 118, r11, 0x0
	//bo 17 cr 1 ctr 2 -> taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 17, 22, Lc60
	li r10, 1
Lc60:	mfctr r11
	CHECK 119, r10, 0
	CHECK 120, r11, 0x1
	//bo 18 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 18, 22, Lc61
	li r10, 1
Lc61:	mfctr r11
	CHECK 121, r10, 1
	CHECK 122, r11, 0xFFFFFFFF
	//bo 18 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 18, 22, Lc62
	li r10, 1
Lc62:	mfctr r11
	CHECK 123, r10, 0
	CHECK 124, r11, 0x0
	//bo 18 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 18, 22, Lc63
	li r10, 1
Lc63:	mfctr r11
	CHECK 125, r10, 1
	CHECK 126, r11, 0x1
	//bo 18 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 18, 22, Lc64
	li r10, 1
Lc64:	mfctr r11
	CHECK 127, r10, 1
	CHECK 128, r11, 0xFFFFFFFF
	//bo 18 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 18, 22, Lc65
	li r10, 1
Lc65:	mfctr r11
	CHECK 129, r10, 0
	CHECK 130, r11, 0x0
	//bo 18 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 18, 22, Lc66
	li r10, 1
Lc66:	mfctr r11
	CHECK 131, r10, 1
	CHECK 132, r11, 0x1
	//bo 19 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bc 19, 22, Lc67
	li r10, 1
Lc67:	mfctr r11
	CHECK 133, r10, 1
	CHECK 134, r11, 0xFFFFFFFF
	//bo 19 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 19, 22, Lc68
	li r10, 1
Lc68:	mfctr r11
	CHECK 135, r10, 0
	CHECK 136, r11, 0x0
	//bo 19 cr 0 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bc 19, 22, Lc69
	li r10, 1
Lc69:	mfctr r11
	CHECK 137, r10, 1
	CHECK 138, r11, 0x1
	//bo 19 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bc 19, 22, Lc70
	li r10, 1
Lc70:	mfctr r11
	CHECK 139, r10, 1
	CHECK 140, r11, 0xFFFFFFFF
	//bo 19 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 19, 22, Lc71
	li r10, 1
Lc71:	mfctr r11
	CHECK 141, r10, 0
	CHECK 142, r11, 0x0
	//bo 19 cr 1 ctr 2 -> not taken
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bc 19, 22, Lc72
	li r10, 1
Lc72:	mfctr r11
	CHECK 143, r10, 1
	CHECK 144, r11, 0x1
	//bo 4 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 4, 22, Lc73
	li r10, 1
Lc73:	mfctr r11
	CHECK 145, r10, 0
	CHECK 146, r11, 0x1
	//bo 4 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 4, 22, Lc74
	li r10, 1
Lc74:	mfctr r11
	CHECK 147, r10, 1
	CHECK 148, r11, 0x1
	//bo 5 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 5, 22, Lc75
	li r10, 1
Lc75:	mfctr r11
	CHECK 149, r10, 0
	CHECK 150, r11, 0x1
	//bo 5 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 5, 22, Lc76
	li r10, 1
Lc76:	mfctr r11
	CHECK 151, r10, 1
	CHECK 152, r11, 0x1
	//bo 12 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 12, 22, Lc77
	li r10, 1
Lc77:	mfctr r11
	CHECK 153, r10, 1
	CHECK 154, r11, 0x1
	//bo 12 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 12, 22, Lc78
	li r10, 1
Lc78:	mfctr r11
	CHECK 155, r10, 0
	CHECK 156, r11, 0x1
	//bo 13 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 13, 22, Lc79
	li r10, 1
Lc79:	mfctr r11
	CHECK 157, r10, 1
	CHECK 158, r11, 0x1
	//bo 13 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 13, 22, Lc80
	li r10, 1
Lc80:	mfctr r11
	CHECK 159, r10, 0
	CHECK 160, r11, 0x1
	//bo 20 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bc 20, 22, Lc81
	li r10, 1
Lc81:	mfctr r11
	CHECK 161, r10, 0
	CHECK 162, r11, 0x1
	//bo 20 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bc 20, 22, Lc82
	li r10, 1
Lc82:	mfctr r11
	CHECK 163, r10, 0
	CHECK 164, r11, 0x1

	//bcl , lr = next address either way
	//bo 0 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 0, 22, Lc83
Lc84:	li r10, 1
Lc83:	mflr r12
	mfctr r11
	LI32 r13, Lc84
	CHECK 165, r10, 0
	CHECK 166, r11, 0xFFFFFFFF
	CHECK_REG 167, r12, r13
	//bo 0 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 0, 22, Lc85
Lc86:	li r10, 1
Lc85:	mflr r12
	mfctr r11
	LI32 r13, Lc86
	CHECK 168, r10, 1
	CHECK 169, r11, 0x0
	CHECK_REG 170, r12, r13
	//bo 0 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 0, 22, Lc87
Lc88:	li r10, 1
Lc87:	mflr r12
	mfctr r11
	LI32 r13, Lc88
	CHECK 171, r10, 1
	CHECK 172, r11, 0xFFFFFFFF
	CHECK_REG 173, r12, r13
	//bo 0 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 0, 22, Lc89
Lc90:	li r10, 1
Lc89:	mflr r12
	mfctr r11
	LI32 r13, Lc90
	CHECK 174, r10, 1
	CHECK 175, r11, 0x0
	CHECK_REG 176, r12, r13
	//bo 1 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 1, 22, Lc91
Lc92:	li r10, 1
Lc91:	mflr r12
	mfctr r11
	LI32 r13, Lc92
	CHECK 177, r10, 0
	CHECK 178, r11, 0xFFFFFFFF
	CHECK_REG 179, r12, r13
	//bo 1 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 1, 22, Lc93
Lc94:	li r10, 1
Lc93:	mflr r12
	mfctr r11
	LI32 r13, Lc94
	CHECK 180, r10, 1
	CHECK 181, r11, 0x0
	CHECK_REG 182, r12, r13
	//bo 1 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 1, 22, Lc95
Lc96:	li r10, 1
Lc95:	mflr r12
	mfctr r11
	LI32 r13, Lc96
	CHECK 183, r10, 1
	CHECK 184, r11, 0xFFFFFFFF
	CHECK_REG 185, r12, r13
	//bo 1 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 1, 22, Lc97
Lc98:	li r10, 1
Lc97:	mflr r12
	mfctr r11
	LI32 r13, Lc98
	CHECK 186, r10, 1
	CHECK 187, r11, 0x0
	CHECK_REG 188, r12, r13
	//bo 2 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 2, 22, Lc99
Lc100:	li r10, 1
Lc99:	mflr r12
	mfctr r11
	LI32 r13, Lc100
	CHECK 189, r10, 1
	CHECK 190, r11, 0xFFFFFFFF
	CHECK_REG 191, r12, r13
	//bo 2 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 2, 22, Lc101
Lc102:	li r10, 1
Lc101:	mflr r12
	mfctr r11
	LI32 r13, Lc102
	CHECK 192, r10, 0
	CHECK 193, r11, 0x0
	CHECK_REG 194, r12, r13
	//bo 2 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 2, 22, Lc103
Lc104:	li r10, 1
Lc103:	mflr r12
	mfctr r11
	LI32 r13, Lc104
	CHECK 195, r10, 1
	CHECK 196, r11, 0xFFFFFFFF
	CHECK_REG 197, r12, r13
	//bo 2 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 2, 22, Lc105
Lc106:	li r10, 1
Lc105:	mflr r12
	mfctr r11
	LI32 r13, Lc106
	CHECK 198, r10, 1
	CHECK 199, r11, 0x0
	CHECK_REG 200, r12, r13
	//bo 3 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 3, 22, Lc107
Lc108:	li r10, 1
Lc107:	mflr r12
	mfctr r11
	LI32 r13, Lc108
	CHECK 201, r10, 1
	CHECK 202, r11, 0xFFFFFFFF
	CHECK_REG 203, r12, r13
	//bo 3 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 3, 22, Lc109
Lc110:	li r10, 1
Lc109:	mflr r12
	mfctr r11
	LI32 r13, Lc110
	CHECK 204, r10, 0
	CHECK 205, r11, 0x0
	CHECK_REG 206, r12, r13
	//bo 3 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 3, 22, Lc111
Lc112:	li r10, 1
Lc111:	mflr r12
	mfctr r11
	LI32 r13, Lc112
	CHECK 207, r10, 1
	CHECK 208, r11, 0xFFFFFFFF
	CHECK_REG 209, r12, r13
	//bo 3 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 3, 22, Lc113
Lc114:	li r10, 1
Lc113:	mflr r12
	mfctr r11
	LI32 r13, Lc114
	CHECK 210, r10, 1
	CHECK 211, r11, 0x0
	CHECK_REG 212, r12, r13
	//bo 8 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 8, 22, Lc115
Lc116:	li r10, 1
Lc115:	mflr r12
	mfctr r11
	LI32 r13, Lc116
	CHECK 213, r10, 1
	CHECK 214, r11, 0xFFFFFFFF
	CHECK_REG 215, r12, r13
	//bo 8 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 8, 22, Lc117
Lc118:	li r10, 1
Lc117:	mflr r12
	mfctr r11
	LI32 r13, Lc118
	CHECK 216, r10, 1
	CHECK 217, r11, 0x0
	CHECK_REG 218, r12, r13
	//bo 8 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 8, 22, Lc119
Lc120:	li r10, 1
Lc119:	mflr r12
	mfctr r11
	LI32 r13, Lc120
	CHECK 219, r10, 0
	CHECK 220, r11, 0xFFFFFFFF
	CHECK_REG 221, r12, r13
	//bo 8 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 8, 22, Lc121
Lc122:	li r10, 1
Lc121:	mflr r12
	mfctr r11
	LI32 r13, Lc122
	CHECK 222, r10, 1
	CHECK 223, r11, 0x0
	CHECK_REG 224, r12, r13
	//bo 9 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 9, 22, Lc123
Lc124:	li r10, 1
Lc123:	mflr r12
	mfctr r11
	LI32 r13, Lc124
	CHECK 225, r10, 1
	CHECK 226, r11, 0xFFFFFFFF
	CHECK_REG 227, r12, r13
	//bo 9 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 9, 22, Lc125
Lc126:	li r10, 1
Lc125:	mflr r12
	mfctr r11
	LI32 r13, Lc126
	CHECK 228, r10, 1
	CHECK 229, r11, 0x0
	CHECK_REG 230, r12, r13
	//bo 9 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 9, 22, Lc127
Lc128:	li r10, 1
Lc127:	mflr r12
	mfctr r11
	LI32 r13, Lc128
	CHECK 231, r10, 0
	CHECK 232, r11, 0xFFFFFFFF
	CHECK_REG 233, r12, r13
	//bo 9 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 9, 22, Lc129
Lc130:	li r10, 1
Lc129:	mflr r12
	mfctr r11
	LI32 r13, Lc130
	CHECK 234, r10, 1
	CHECK 235, r11, 0x0
	CHECK_REG 236, r12, r13
	//bo 10 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 10, 22, Lc131
Lc132:	li r10, 1
Lc131:	mflr r12
	mfctr r11
	LI32 r13, Lc132
	CHECK 237, r10, 1
	CHECK 238, r11, 0xFFFFFFFF
	CHECK_REG 239, r12, r13
	//bo 10 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 10, 22, Lc133
Lc134:	li r10, 1
Lc133:	mflr r12
	mfctr r11
	LI32 r13, Lc134
	CHECK 240, r10, 1
	CHECK 241, r11, 0x0
	CHECK_REG 242, r12, r13
	//bo 10 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 10, 22, Lc135
Lc136:	li r10, 1
Lc135:	mflr r12
	mfctr r11
	LI32 r13, Lc136
	CHECK 243, r10, 1
	CHECK 244, r11, 0xFFFFFFFF
	CHECK_REG 245, r12, r13
	//bo 10 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 10, 22, Lc137
Lc138:	li r10, 1
Lc137:	mflr r12
	mfctr r11
	LI32 r13, Lc138
	CHECK 246, r10, 0
	CHECK 247, r11, 0x0
	CHECK_REG 248, r12, r13
	//bo 11 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 11, 22, Lc139
Lc140:	li r10, 1
Lc139:	mflr r12
	mfctr r11
	LI32 r13, Lc140
	CHECK 249, r10, 1
	CHECK 250, r11, 0xFFFFFFFF
	CHECK_REG 251, r12, r13
	//bo 11 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 11, 22, Lc141
Lc142:	li r10, 1
Lc141:	mflr r12
	mfctr r11
	LI32 r13, Lc142
	CHECK 252, r10, 1
	CHECK 253, r11, 0x0
	CHECK_REG 254, r12, r13
	//bo 11 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 11, 22, Lc143
Lc144:	li r10, 1
Lc143:	mflr r12
	mfctr r11
	LI32 r13, Lc144
	CHECK 255, r10, 1
	CHECK 256, r11, 0xFFFFFFFF
	CHECK_REG 257, r12, r13
	//bo 11 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 11, 22, Lc145
Lc146:	li r10, 1
Lc145:	mflr r12
	mfctr r11
	LI32 r13, Lc146
	CHECK 258, r10, 0
	CHECK 259, r11, 0x0
	CHECK_REG 260, r12, r13
	//bo 16 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 16, 22, Lc147
Lc148:	li r10, 1
Lc147:	mflr r12
	mfctr r11
	LI32 r13, Lc148
	CHECK 261, r10, 0
	CHECK 262, r11, 0xFFFFFFFF
	CHECK_REG 263, r12, r13
	//bo 16 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 16, 22, Lc149
Lc150:	li r10, 1
Lc149:	mflr r12
	mfctr r11
	LI32 r13, Lc150
	CHECK 264, r10, 1
	CHECK 265, r11, 0x0
	CHECK_REG 266, r12, r13
	//bo 16 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 16, 22, Lc151
Lc152:	li r10, 1
Lc151:	mflr r12
	mfctr r11
	LI32 r13, Lc152
	CHECK 267, r10, 0
	CHECK 268, r11, 0xFFFFFFFF
	CHECK_REG 269, r12, r13
	//bo 16 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 16, 22, Lc153
Lc154:	li r10, 1
Lc153:	mflr r12
	mfctr r11
	LI32 r13, Lc154
	CHECK 270, r10, 1
	CHECK 271, r11, 0x0
	CHECK_REG 272, r12, r13
	//bo 17 cr 0 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 17, 22, Lc155
Lc156:	li r10, 1
Lc155:	mflr r12
	mfctr r11
	LI32 r13, Lc156
	CHECK 273, r10, 0
	CHECK 274, r11, 0xFFFFFFFF
	CHECK_REG 275, r12, r13
	//bo 17 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 17, 22, Lc157
Lc158:	li r10, 1
Lc157:	mflr r12
	mfctr r11
	LI32 r13, Lc158
	CHECK 276, r10, 1
	CHECK 277, r11, 0x0
	CHECK_REG 278, r12, r13
	//bo 17 cr 1 ctr 0 -> taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 17, 22, Lc159
Lc160:	li r10, 1
Lc159:	mflr r12
	mfctr r11
	LI32 r13, Lc160
	CHECK 279, r10, 0
	CHECK 280, r11, 0xFFFFFFFF
	CHECK_REG 281, r12, r13
	//bo 17 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 17, 22, Lc161
Lc162:	li r10, 1
Lc161:	mflr r12
	mfctr r11
	LI32 r13, Lc162
	CHECK 282, r10, 1
	CHECK 283, r11, 0x0
	CHECK_REG 284, r12, r13
	//bo 18 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 18, 22, Lc163
Lc164:	li r10, 1
Lc163:	mflr r12
	mfctr r11
	LI32 r13, Lc164
	CHECK 285, r10, 1
	CHECK 286, r11, 0xFFFFFFFF
	CHECK_REG 287, r12, r13
	//bo 18 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 18, 22, Lc165
Lc166:	li r10, 1
Lc165:	mflr r12
	mfctr r11
	LI32 r13, Lc166
	CHECK 288, r10, 0
	CHECK 289, r11, 0x0
	CHECK_REG 290, r12, r13
	//bo 18 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 18, 22, Lc167
Lc168:	li r10, 1
Lc167:	mflr r12
	mfctr r11
	LI32 r13, Lc168
	CHECK 291, r10, 1
	CHECK 292, r11, 0xFFFFFFFF
	CHECK_REG 293, r12, r13
	//bo 18 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 18, 22, Lc169
Lc170:	li r10, 1
Lc169:	mflr r12
	mfctr r11
	LI32 r13, Lc170
	CHECK 294, r10, 0
	CHECK 295, r11, 0x0
	CHECK_REG 296, r12, r13
	//bo 19 cr 0 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bcl 19, 22, Lc171
Lc172:	li r10, 1
Lc171:	mflr r12
	mfctr r11
	LI32 r13, Lc172
	CHECK 297, r10, 1
	CHECK 298, r11, 0xFFFFFFFF
	CHECK_REG 299, r12, r13
	//bo 19 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 19, 22, Lc173
Lc174:	li r10, 1
Lc173:	mflr r12
	mfctr r11
	LI32 r13, Lc174
	CHECK 300, r10, 0
	CHECK 301, r11, 0x0
	CHECK_REG 302, r12, r13
	//bo 19 cr 1 ctr 0 -> not taken
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bcl 19, 22, Lc175
Lc176:	li r10, 1
Lc175:	mflr r12
	mfctr r11
	LI32 r13, Lc176
	CHECK 303, r10, 1
	CHECK 304, r11, 0xFFFFFFFF
	CHECK_REG 305, r12, r13
	//bo 19 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 19, 22, Lc177
Lc178:	li r10, 1
Lc177:	mflr r12
	mfctr r11
	LI32 r13, Lc178
	CHECK 306, r10, 0
	CHECK 307, r11, 0x0
	CHECK_REG 308, r12, r13
	//bo 4 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 4, 22, Lc179
Lc180:	li r10, 1
Lc179:	mflr r12
	mfctr r11
	LI32 r13, Lc180
	CHECK 309, r10, 0
	CHECK 310, r11, 0x1
	CHECK_REG 311, r12, r13
	//bo 4 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 4, 22, Lc181
Lc182:	li r10, 1
Lc181:	mflr r12
	mfctr r11
	LI32 r13, Lc182
	CHECK 312, r10, 1
	CHECK 313, r11, 0x1
	CHECK_REG 314, r12, r13
	//bo 5 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 5, 22, Lc183
Lc184:	li r10, 1
Lc183:	mflr r12
	mfctr r11
	LI32 r13, Lc184
	CHECK 315, r10, 0
	CHECK 316, r11, 0x1
	CHECK_REG 317, r12, r13
	//bo 5 cr 1 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 5, 22, Lc185
Lc186:	li r10, 1
Lc185:	mflr r12
	mfctr r11
	LI32 r13, Lc186
	CHECK 318, r10, 1
	CHECK 319, r11, 0x1
	CHECK_REG 320, r12, r13
	//bo 12 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 12, 22, Lc187
Lc188:	li r10, 1
Lc187:	mflr r12
	mfctr r11
	LI32 r13, Lc188
	CHECK 321, r10, 1
	CHECK 322, r11, 0x1
	CHECK_REG 323, r12, r13
	//bo 12 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 12, 22, Lc189
Lc190:	li r10, 1
Lc189:	mflr r12
	mfctr r11
	LI32 r13, Lc190
	CHECK 324, r10, 0
	CHECK 325, r11, 0x1
	CHECK_REG 326, r12, r13
	//bo 13 cr 0 ctr 1 -> not taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 13, 22, Lc191
Lc192:	li r10, 1
Lc191:	mflr r12
	mfctr r11
	LI32 r13, Lc192
	CHECK 327, r10, 1
	CHECK 328, r11, 0x1
	CHECK_REG 329, r12, r13
	//bo 13 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 13, 22, Lc193
Lc194:	li r10, 1
Lc193:	mflr r12
	mfctr r11
	LI32 r13, Lc194
	CHECK 330, r10, 0
	CHECK 331, r11, 0x1
	CHECK_REG 332, r12, r13
	//bo 20 cr 0 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bcl 20, 22, Lc195
Lc196:	li r10, 1
Lc195:	mflr r12
	mfctr r11
	LI32 r13, Lc196
	CHECK 333, r10, 0
	CHECK 334, r11, 0x1
	CHECK_REG 335, r12, r13
	//bo 20 cr 1 ctr 1 -> taken
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bcl 20, 22, Lc197
Lc198:	li r10, 1
Lc197:	mflr r12
	mfctr r11
	LI32 r13, Lc198
	CHECK 336, r10, 0
	CHECK 337, r11, 0x1
	CHECK_REG 338, r12, r13

	//bclr , target = lr (low 2 bits ignored)
	//bo 0 cr 0 ctr 0 -> taken
	LI32 r0, Lc199+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc199:	mfctr r11
	CHECK 339, r10, 0
	CHECK 340, r11, 0xFFFFFFFF
	//bo 0 cr 0 ctr 1 -> not taken
	LI32 r0, Lc200+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc200:	mfctr r11
	CHECK 341, r10, 1
	CHECK 342, r11, 0x0
	//bo 0 cr 0 ctr 2 -> taken
	LI32 r0, Lc201+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc201:	mfctr r11
	CHECK 343, r10, 0
	CHECK 344, r11, 0x1
	//bo 0 cr 1 ctr 0 -> not taken
	LI32 r0, Lc202+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc202:	mfctr r11
	CHECK 345, r10, 1
	CHECK 346, r11, 0xFFFFFFFF
	//bo 0 cr 1 ctr 1 -> not taken
	LI32 r0, Lc203+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc203:	mfctr r11
	CHECK 347, r10, 1
	CHECK 348, r11, 0x0
	//bo 0 cr 1 ctr 2 -> not taken
	LI32 r0, Lc204+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 0, 22
	li r10, 1
Lc204:	mfctr r11
	CHECK 349, r10, 1
	CHECK 350, r11, 0x1
	//bo 1 cr 0 ctr 0 -> taken
	LI32 r0, Lc205+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc205:	mfctr r11
	CHECK 351, r10, 0
	CHECK 352, r11, 0xFFFFFFFF
	//bo 1 cr 0 ctr 1 -> not taken
	LI32 r0, Lc206+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc206:	mfctr r11
	CHECK 353, r10, 1
	CHECK 354, r11, 0x0
	//bo 1 cr 0 ctr 2 -> taken
	LI32 r0, Lc207+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc207:	mfctr r11
	CHECK 355, r10, 0
	CHECK 356, r11, 0x1
	//bo 1 cr 1 ctr 0 -> not taken
	LI32 r0, Lc208+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc208:	mfctr r11
	CHECK 357, r10, 1
	CHECK 358, r11, 0xFFFFFFFF
	//bo 1 cr 1 ctr 1 -> not taken
	LI32 r0, Lc209+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc209:	mfctr r11
	CHECK 359, r10, 1
	CHECK 360, r11, 0x0
	//bo 1 cr 1 ctr 2 -> not taken
	LI32 r0, Lc210+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 1, 22
	li r10, 1
Lc210:	mfctr r11
	CHECK 361, r10, 1
	CHECK 362, r11, 0x1
	//bo 2 cr 0 ctr 0 -> not taken
	LI32 r0, Lc211+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc211:	mfctr r11
	CHECK 363, r10, 1
	CHECK 364, r11, 0xFFFFFFFF
	//bo 2 cr 0 ctr 1 -> taken
	LI32 r0, Lc212+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc212:	mfctr r11
	CHECK 365, r10, 0
	CHECK 366, r11, 0x0
	//bo 2 cr 0 ctr 2 -> not taken
	LI32 r0, Lc213+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc213:	mfctr r11
	CHECK 367, r10, 1
	CHECK 368, r11, 0x1
	//bo 2 cr 1 ctr 0 -> not taken
	LI32 r0, Lc214+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc214:	mfctr r11
	CHECK 369, r10, 1
	CHECK 370, r11, 0xFFFFFFFF
	//bo 2 cr 1 ctr 1 -> not taken
	LI32 r0, Lc215+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc215:	mfctr r11
	CHECK 371, r10, 1
	CHECK 372, r11, 0x0
	//bo 2 cr 1 ctr 2 -> not taken
	LI32 r0, Lc216+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 2, 22
	li r10, 1
Lc216:	mfctr r11
	CHECK 373, r10, 1
	CHECK 374, r11, 0x1
	//bo 3 cr 0 ctr 0 -> not taken
	LI32 r0, Lc217+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc217:	mfctr r11
	CHECK 375, r10, 1
	CHECK 376, r11, 0xFFFFFFFF
	//bo 3 cr 0 ctr 1 -> taken
	LI32 r0, Lc218+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc218:	mfctr r11
	CHECK 377, r10, 0
	CHECK 378, r11, 0x0
	//bo 3 cr 0 ctr 2 -> not taken
	LI32 r0, Lc219+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc219:	mfctr r11
	CHECK 379, r10, 1
	CHECK 380, r11, 0x1
	//bo 3 cr 1 ctr 0 -> not taken
	LI32 r0, Lc220+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc220:	mfctr r11
	CHECK 381, r10, 1
	CHECK 382, r11, 0xFFFFFFFF
	//bo 3 cr 1 ctr 1 -> not taken
	LI32 r0, Lc221+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc221:	mfctr r11
	CHECK 383, r10, 1
	CHECK 384, r11, 0x0
	//bo 3 cr 1 ctr 2 -> not taken
	LI32 r0, Lc222+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 3, 22
	li r10, 1
Lc222:	mfctr r11
	CHECK 385, r10, 1
	CHECK 386, r11, 0x1
	//bo 8 cr 0 ctr 0 -> not taken
	LI32 r0, Lc223+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc223:	mfctr r11
	CHECK 387, r10, 1
	CHECK 388, r11, 0xFFFFFFFF
	//bo 8 cr 0 ctr 1 -> not taken
	LI32 r0, Lc224+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc224:	mfctr r11
	CHECK 389, r10, 1
	CHECK 390, r11, 0x0
	//bo 8 cr 0 ctr 2 -> not taken
	LI32 r0, Lc225+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc225:	mfctr r11
	CHECK 391, r10, 1
	CHECK 392, r11, 0x1
	//bo 8 cr 1 ctr 0 -> taken
	LI32 r0, Lc226+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc226:	mfctr r11
	CHECK 393, r10, 0
	CHECK 394, r11, 0xFFFFFFFF
	//bo 8 cr 1 ctr 1 -> not taken
	LI32 r0, Lc227+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc227:	mfctr r11
	CHECK 395, r10, 1
	CHECK 396, r11, 0x0
	//bo 8 cr 1 ctr 2 -> taken
	LI32 r0, Lc228+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 8, 22
	li r10, 1
Lc228:	mfctr r11
	CHECK 397, r10, 0
	CHECK 398, r11, 0x1
	//bo 9 cr 0 ctr 0 -> not taken
	LI32 r0, Lc229+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc229:	mfctr r11
	CHECK 399, r10, 1
	CHECK 400, r11, 0xFFFFFFFF
	//bo 9 cr 0 ctr 1 -> not taken
	LI32 r0, Lc230+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc230:	mfctr r11
	CHECK 401, r10, 1
	CHECK 402, r11, 0x0
	//bo 9 cr 0 ctr 2 -> not taken
	LI32 r0, Lc231+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc231:	mfctr r11
	CHECK 403, r10, 1
	CHECK 404, r11, 0x1
	//bo 9 cr 1 ctr 0 -> taken
	LI32 r0, Lc232+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc232:	mfctr r11
	CHECK 405, r10, 0
	CHECK 406, r11, 0xFFFFFFFF
	//bo 9 cr 1 ctr 1 -> not taken
	LI32 r0, Lc233+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc233:	mfctr r11
	CHECK 407, r10, 1
	CHECK 408, r11, 0x0
	//bo 9 cr 1 ctr 2 -> taken
	LI32 r0, Lc234+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 9, 22
	li r10, 1
Lc234:	mfctr r11
	CHECK 409, r10, 0
	CHECK 410, r11, 0x1
	//bo 10 cr 0 ctr 0 -> not taken
	LI32 r0, Lc235+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc235:	mfctr r11
	CHECK 411, r10, 1
	CHECK 412, r11, 0xFFFFFFFF
	//bo 10 cr 0 ctr 1 -> not taken
	LI32 r0, Lc236+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc236:	mfctr r11
	CHECK 413, r10, 1
	CHECK 414, r11, 0x0
	//bo 10 cr 0 ctr 2 -> not taken
	LI32 r0, Lc237+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc237:	mfctr r11
	CHECK 415, r10, 1
	CHECK 416, r11, 0x1
	//bo 10 cr 1 ctr 0 -> not taken
	LI32 r0, Lc238+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc238:	mfctr r11
	CHECK 417, r10, 1
	CHECK 418, r11, 0xFFFFFFFF
	//bo 10 cr 1 ctr 1 -> taken
	LI32 r0, Lc239+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc239:	mfctr r11
	CHECK 419, r10, 0
	CHECK 420, r11, 0x0
	//bo 10 cr 1 ctr 2 -> not taken
	LI32 r0, Lc240+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 10, 22
	li r10, 1
Lc240:	mfctr r11
	CHECK 421, r10, 1
	CHECK 422, r11, 0x1
	//bo 11 cr 0 ctr 0 -> not taken
	LI32 r0, Lc241+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc241:	mfctr r11
	CHECK 423, r10, 1
	CHECK 424, r11, 0xFFFFFFFF
	//bo 11 cr 0 ctr 1 -> not taken
	LI32 r0, Lc242+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc242:	mfctr r11
	CHECK 425, r10, 1
	CHECK 426, r11, 0x0
	//bo 11 cr 0 ctr 2 -> not taken
	LI32 r0, Lc243+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc243:	mfctr r11
	CHECK 427, r10, 1
	CHECK 428, r11, 0x1
	//bo 11 cr 1 ctr 0 -> not taken
	LI32 r0, Lc244+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc244:	mfctr r11
	CHECK 429, r10, 1
	CHECK 430, r11, 0xFFFFFFFF
	//bo 11 cr 1 ctr 1 -> taken
	LI32 r0, Lc245+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc245:	mfctr r11
	CHECK 431, r10, 0
	CHECK 432, r11, 0x0
	//bo 11 cr 1 ctr 2 -> not taken
	LI32 r0, Lc246+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 11, 22
	li r10, 1
Lc246:	mfctr r11
	CHECK 433, r10, 1
	CHECK 434, r11, 0x1
	//bo 16 cr 0 ctr 0 -> taken
	LI32 r0, Lc247+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc247:	mfctr r11
	CHECK 435, r10, 0
	CHECK 436, r11, 0xFFFFFFFF
	//bo 16 cr 0 ctr 1 -> not taken
	LI32 r0, Lc248+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc248:	mfctr r11
	CHECK 437, r10, 1
	CHECK 438, r11, 0x0
	//bo 16 cr 0 ctr 2 -> taken
	LI32 r0, Lc249+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc249:	mfctr r11
	CHECK 439, r10, 0
	CHECK 440, r11, 0x1
	//bo 16 cr 1 ctr 0 -> taken
	LI32 r0, Lc250+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc250:	mfctr r11
	CHECK 441, r10, 0
	CHECK 442, r11, 0xFFFFFFFF
	//bo 16 cr 1 ctr 1 -> not taken
	LI32 r0, Lc251+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc251:	mfctr r11
	CHECK 443, r10, 1
	CHECK 444, r11, 0x0
	//bo 16 cr 1 ctr 2 -> taken
	LI32 r0, Lc252+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 16, 22
	li r10, 1
Lc252:	mfctr r11
	CHECK 445, r10, 0
	CHECK 446, r11, 0x1
	//bo 17 cr 0 ctr 0 -> taken
	LI32 r0, Lc253+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc253:	mfctr r11
	CHECK 447, r10, 0
	CHECK 448, r11, 0xFFFFFFFF
	//bo 17 cr 0 ctr 1 -> not taken
	LI32 r0, Lc254+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc254:	mfctr r11
	CHECK 449, r10, 1
	CHECK 450, r11, 0x0
	//bo 17 cr 0 ctr 2 -> taken
	LI32 r0, Lc255+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc255:	mfctr r11
	CHECK 451, r10, 0
	CHECK 452, r11, 0x1
	//bo 17 cr 1 ctr 0 -> taken
	LI32 r0, Lc256+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc256:	mfctr r11
	CHECK 453, r10, 0
	CHECK 454, r11, 0xFFFFFFFF
	//bo 17 cr 1 ctr 1 -> not taken
	LI32 r0, Lc257+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc257:	mfctr r11
	CHECK 455, r10, 1
	CHECK 456, r11, 0x0
	//bo 17 cr 1 ctr 2 -> taken
	LI32 r0, Lc258+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 17, 22
	li r10, 1
Lc258:	mfctr r11
	CHECK 457, r10, 0
	CHECK 458, r11, 0x1
	//bo 18 cr 0 ctr 0 -> not taken
	LI32 r0, Lc259+0
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc259:	mfctr r11
	CHECK 459, r10, 1
	CHECK 460, r11, 0xFFFFFFFF
	//bo 18 cr 0 ctr 1 -> taken
	LI32 r0, Lc260+1
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc260:	mfctr r11
	CHECK 461, r10, 0
	CHECK 462, r11, 0x0
	//bo 18 cr 0 ctr 2 -> not taken
	LI32 r0, Lc261+2
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc261:	mfctr r11
	CHECK 463, r10, 1
	CHECK 464, r11, 0x1
	//bo 18 cr 1 ctr 0 -> not taken
	LI32 r0, Lc262+3
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc262:	mfctr r11
	CHECK 465, r10, 1
	CHECK 466, r11, 0xFFFFFFFF
	//bo 18 cr 1 ctr 1 -> taken
	LI32 r0, Lc263+0
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc263:	mfctr r11
	CHECK 467, r10, 0
	CHECK 468, r11, 0x0
	//bo 18 cr 1 ctr 2 -> not taken
	LI32 r0, Lc264+1
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 18, 22
	li r10, 1
Lc264:	mfctr r11
	CHECK 469, r10, 1
	CHECK 470, r11, 0x1
	//bo 19 cr 0 ctr 0 -> not taken
	LI32 r0, Lc265+2
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc265:	mfctr r11
	CHECK 471, r10, 1
	CHECK 472, r11, 0xFFFFFFFF
	//bo 19 cr 0 ctr 1 -> taken
	LI32 r0, Lc266+3
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc266:	mfctr r11
	CHECK 473, r10, 0
	CHECK 474, r11, 0x0
	//bo 19 cr 0 ctr 2 -> not taken
	LI32 r0, Lc267+0
	mtlr r0
	li r0, 2
	mtctr r0
	crclr 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc267:	mfctr r11
	CHECK 475, r10, 1
	CHECK 476, r11, 0x1
	//bo 19 cr 1 ctr 0 -> not taken
	LI32 r0, Lc268+1
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc268:	mfctr r11
	CHECK 477, r10, 1
	CHECK 478, r11, 0xFFFFFFFF
	//bo 19 cr 1 ctr 1 -> taken
	LI32 r0, Lc269+2
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc269:	mfctr r11
	CHECK 479, r10, 0
	CHECK 480, r11, 0x0
	//bo 19 cr 1 ctr 2 -> not taken
	LI32 r0, Lc270+3
	mtlr r0
	li r0, 2
	mtctr r0
	crset 22
	li r10, 0
	bclr 19, 22
	li r10, 1
Lc270:	mfctr r11
	CHECK 481, r10, 1
	CHECK 482, r11, 0x1
	//bo 4 cr 0 ctr 1 -> taken
	LI32 r0, Lc271+0
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 4, 22
	li r10, 1
Lc271:	mfctr r11
	CHECK 483, r10, 0
	CHECK 484, r11, 0x1
	//bo 4 cr 1 ctr 1 -> not taken
	LI32 r0, Lc272+1
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 4, 22
	li r10, 1
Lc272:	mfctr r11
	CHECK 485, r10, 1
	CHECK 486, r11, 0x1
	//bo 5 cr 0 ctr 1 -> taken
	LI32 r0, Lc273+2
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 5, 22
	li r10, 1
Lc273:	mfctr r11
	CHECK 487, r10, 0
	CHECK 488, r11, 0x1
	//bo 5 cr 1 ctr 1 -> not taken
	LI32 r0, Lc274+3
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 5, 22
	li r10, 1
Lc274:	mfctr r11
	CHECK 489, r10, 1
	CHECK 490, r11, 0x1
	//bo 12 cr 0 ctr 1 -> not taken
	LI32 r0, Lc275+0
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 12, 22
	li r10, 1
Lc275:	mfctr r11
	CHECK 491, r10, 1
	CHECK 492, r11, 0x1
	//bo 12 cr 1 ctr 1 -> taken
	LI32 r0, Lc276+1
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 12, 22
	li r10, 1
Lc276:	mfctr r11
	CHECK 493, r10, 0
	CHECK 494, r11, 0x1
	//bo 13 cr 0 ctr 1 -> not taken
	LI32 r0, Lc277+2
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 13, 22
	li r10, 1
Lc277:	mfctr r11
	CHECK 495, r10, 1
	CHECK 496, r11, 0x1
	//bo 13 cr 1 ctr 1 -> taken
	LI32 r0, Lc278+3
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 13, 22
	li r10, 1
Lc278:	mfctr r11
	CHECK 497, r10, 0
	CHECK 498, r11, 0x1
	//bo 20 cr 0 ctr 1 -> taken
	LI32 r0, Lc279+0
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclr 20, 22
	li r10, 1
Lc279:	mfctr r11
	CHECK 499, r10, 0
	CHECK 500, r11, 0x1
	//bo 20 cr 1 ctr 1 -> taken
	LI32 r0, Lc280+1
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclr 20, 22
	li r10, 1
Lc280:	mfctr r11
	CHECK 501, r10, 0
	CHECK 502, r11, 0x1

	//bclrl , jumps to the old lr , lr = next address either way
	//bo 0 cr 0 ctr 0 -> taken
	LI32 r0, Lc281
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 0, 22
Lc282:	li r10, 1
Lc281:	mflr r12
	mfctr r11
	LI32 r13, Lc282
	CHECK 503, r10, 0
	CHECK 504, r11, 0xFFFFFFFF
	CHECK_REG 505, r12, r13
	//bo 0 cr 0 ctr 1 -> not taken
	LI32 r0, Lc283
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 0, 22
Lc284:	li r10, 1
Lc283:	mflr r12
	mfctr r11
	LI32 r13, Lc284
	CHECK 506, r10, 1
	CHECK 507, r11, 0x0
	CHECK_REG 508, r12, r13
	//bo 0 cr 1 ctr 0 -> not taken
	LI32 r0, Lc285
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 0, 22
Lc286:	li r10, 1
Lc285:	mflr r12
	mfctr r11
	LI32 r13, Lc286
	CHECK 509, r10, 1
	CHECK 510, r11, 0xFFFFFFFF
	CHECK_REG 511, r12, r13
	//bo 0 cr 1 ctr 1 -> not taken
	LI32 r0, Lc287
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 0, 22
Lc288:	li r10, 1
Lc287:	mflr r12
	mfctr r11
	LI32 r13, Lc288
	CHECK 512, r10, 1
	CHECK 513, r11, 0x0
	CHECK_REG 514, r12, r13
	//bo 1 cr 0 ctr 0 -> taken
	LI32 r0, Lc289
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 1, 22
Lc290:	li r10, 1
Lc289:	mflr r12
	mfctr r11
	LI32 r13, Lc290
	CHECK 515, r10, 0
	CHECK 516, r11, 0xFFFFFFFF
	CHECK_REG 517, r12, r13
	//bo 1 cr 0 ctr 1 -> not taken
	LI32 r0, Lc291
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 1, 22
Lc292:	li r10, 1
Lc291:	mflr r12
	mfctr r11
	LI32 r13, Lc292
	CHECK 518, r10, 1
	CHECK 519, r11, 0x0
	CHECK_REG 520, r12, r13
	//bo 1 cr 1 ctr 0 -> not taken
	LI32 r0, Lc293
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 1, 22
Lc294:	li r10, 1
Lc293:	mflr r12
	mfctr r11
	LI32 r13, Lc294
	CHECK 521, r10, 1
	CHECK 522, r11, 0xFFFFFFFF
	CHECK_REG 523, r12, r13
	//bo 1 cr 1 ctr 1 -> not taken
	LI32 r0, Lc295
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 1, 22
Lc296:	li r10, 1
Lc295:	mflr r12
	mfctr r11
	LI32 r13, Lc296
	CHECK 524, r10, 1
	CHECK 525, r11, 0x0
	CHECK_REG 526, r12, r13
	//bo 2 cr 0 ctr 0 -> not taken
	LI32 r0, Lc297
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 2, 22
Lc298:	li r10, 1
Lc297:	mflr r12
	mfctr r11
	LI32 r13, Lc298
	CHECK 527, r10, 1
	CHECK 528, r11, 0xFFFFFFFF
	CHECK_REG 529, r12, r13
	//bo 2 cr 0 ctr 1 -> taken
	LI32 r0, Lc299
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 2, 22
Lc300:	li r10, 1
Lc299:	mflr r12
	mfctr r11
	LI32 r13, Lc300
	CHECK 530, r10, 0
	CHECK 531, r11, 0x0
	CHECK_REG 532, r12, r13
	//bo 2 cr 1 ctr 0 -> not taken
	LI32 r0, Lc301
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 2, 22
Lc302:	li r10, 1
Lc301:	mflr r12
	mfctr r11
	LI32 r13, Lc302
	CHECK 533, r10, 1
	CHECK 534, r11, 0xFFFFFFFF
	CHECK_REG 535, r12, r13
	//bo 2 cr 1 ctr 1 -> not taken
	LI32 r0, Lc303
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 2, 22
Lc304:	li r10, 1
Lc303:	mflr r12
	mfctr r11
	LI32 r13, Lc304
	CHECK 536, r10, 1
	CHECK 537, r11, 0x0
	CHECK_REG 538, r12, r13
	//bo 3 cr 0 ctr 0 -> not taken
	LI32 r0, Lc305
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 3, 22
Lc306:	li r10, 1
Lc305:	mflr r12
	mfctr r11
	LI32 r13, Lc306
	CHECK 539, r10, 1
	CHECK 540, r11, 0xFFFFFFFF
	CHECK_REG 541, r12, r13
	//bo 3 cr 0 ctr 1 -> taken
	LI32 r0, Lc307
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 3, 22
Lc308:	li r10, 1
Lc307:	mflr r12
	mfctr r11
	LI32 r13, Lc308
	CHECK 542, r10, 0
	CHECK 543, r11, 0x0
	CHECK_REG 544, r12, r13
	//bo 3 cr 1 ctr 0 -> not taken
	LI32 r0, Lc309
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 3, 22
Lc310:	li r10, 1
Lc309:	mflr r12
	mfctr r11
	LI32 r13, Lc310
	CHECK 545, r10, 1
	CHECK 546, r11, 0xFFFFFFFF
	CHECK_REG 547, r12, r13
	//bo 3 cr 1 ctr 1 -> not taken
	LI32 r0, Lc311
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 3, 22
Lc312:	li r10, 1
Lc311:	mflr r12
	mfctr r11
	LI32 r13, Lc312
	CHECK 548, r10, 1
	CHECK 549, r11, 0x0
	CHECK_REG 550, r12, r13
	//bo 8 cr 0 ctr 0 -> not taken
	LI32 r0, Lc313
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 8, 22
Lc314:	li r10, 1
Lc313:	mflr r12
	mfctr r11
	LI32 r13, Lc314
	CHECK 551, r10, 1
	CHECK 552, r11, 0xFFFFFFFF
	CHECK_REG 553, r12, r13
	//bo 8 cr 0 ctr 1 -> not taken
	LI32 r0, Lc315
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 8, 22
Lc316:	li r10, 1
Lc315:	mflr r12
	mfctr r11
	LI32 r13, Lc316
	CHECK 554, r10, 1
	CHECK 555, r11, 0x0
	CHECK_REG 556, r12, r13
	//bo 8 cr 1 ctr 0 -> taken
	LI32 r0, Lc317
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 8, 22
Lc318:	li r10, 1
Lc317:	mflr r12
	mfctr r11
	LI32 r13, Lc318
	CHECK 557, r10, 0
	CHECK 558, r11, 0xFFFFFFFF
	CHECK_REG 559, r12, r13
	//bo 8 cr 1 ctr 1 -> not taken
	LI32 r0, Lc319
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 8, 22
Lc320:	li r10, 1
Lc319:	mflr r12
	mfctr r11
	LI32 r13, Lc320
	CHECK 560, r10, 1
	CHECK 561, r11, 0x0
	CHECK_REG 562, r12, r13
	//bo 9 cr 0 ctr 0 -> not taken
	LI32 r0, Lc321
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 9, 22
Lc322:	li r10, 1
Lc321:	mflr r12
	mfctr r11
	LI32 r13, Lc322
	CHECK 563, r10, 1
	CHECK 564, r11, 0xFFFFFFFF
	CHECK_REG 565, r12, r13
	//bo 9 cr 0 ctr 1 -> not taken
	LI32 r0, Lc323
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 9, 22
Lc324:	li r10, 1
Lc323:	mflr r12
	mfctr r11
	LI32 r13, Lc324
	CHECK 566, r10, 1
	CHECK 567, r11, 0x0
	CHECK_REG 568, r12, r13
	//bo 9 cr 1 ctr 0 -> taken
	LI32 r0, Lc325
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 9, 22
Lc326:	li r10, 1
Lc325:	mflr r12
	mfctr r11
	LI32 r13, Lc326
	CHECK 569, r10, 0
	CHECK 570, r11, 0xFFFFFFFF
	CHECK_REG 571, r12, r13
	//bo 9 cr 1 ctr 1 -> not taken
	LI32 r0, Lc327
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 9, 22
Lc328:	li r10, 1
Lc327:	mflr r12
	mfctr r11
	LI32 r13, Lc328
	CHECK 572, r10, 1
	CHECK 573, r11, 0x0
	CHECK_REG 574, r12, r13
	//bo 10 cr 0 ctr 0 -> not taken
	LI32 r0, Lc329
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 10, 22
Lc330:	li r10, 1
Lc329:	mflr r12
	mfctr r11
	LI32 r13, Lc330
	CHECK 575, r10, 1
	CHECK 576, r11, 0xFFFFFFFF
	CHECK_REG 577, r12, r13
	//bo 10 cr 0 ctr 1 -> not taken
	LI32 r0, Lc331
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 10, 22
Lc332:	li r10, 1
Lc331:	mflr r12
	mfctr r11
	LI32 r13, Lc332
	CHECK 578, r10, 1
	CHECK 579, r11, 0x0
	CHECK_REG 580, r12, r13
	//bo 10 cr 1 ctr 0 -> not taken
	LI32 r0, Lc333
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 10, 22
Lc334:	li r10, 1
Lc333:	mflr r12
	mfctr r11
	LI32 r13, Lc334
	CHECK 581, r10, 1
	CHECK 582, r11, 0xFFFFFFFF
	CHECK_REG 583, r12, r13
	//bo 10 cr 1 ctr 1 -> taken
	LI32 r0, Lc335
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 10, 22
Lc336:	li r10, 1
Lc335:	mflr r12
	mfctr r11
	LI32 r13, Lc336
	CHECK 584, r10, 0
	CHECK 585, r11, 0x0
	CHECK_REG 586, r12, r13
	//bo 11 cr 0 ctr 0 -> not taken
	LI32 r0, Lc337
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 11, 22
Lc338:	li r10, 1
Lc337:	mflr r12
	mfctr r11
	LI32 r13, Lc338
	CHECK 587, r10, 1
	CHECK 588, r11, 0xFFFFFFFF
	CHECK_REG 589, r12, r13
	//bo 11 cr 0 ctr 1 -> not taken
	LI32 r0, Lc339
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 11, 22
Lc340:	li r10, 1
Lc339:	mflr r12
	mfctr r11
	LI32 r13, Lc340
	CHECK 590, r10, 1
	CHECK 591, r11, 0x0
	CHECK_REG 592, r12, r13
	//bo 11 cr 1 ctr 0 -> not taken
	LI32 r0, Lc341
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 11, 22
Lc342:	li r10, 1
Lc341:	mflr r12
	mfctr r11
	LI32 r13, Lc342
	CHECK 593, r10, 1
	CHECK 594, r11, 0xFFFFFFFF
	CHECK_REG 595, r12, r13
	//bo 11 cr 1 ctr 1 -> taken
	LI32 r0, Lc343
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 11, 22
Lc344:	li r10, 1
Lc343:	mflr r12
	mfctr r11
	LI32 r13, Lc344
	CHECK 596, r10, 0
	CHECK 597, r11, 0x0
	CHECK_REG 598, r12, r13
	//bo 16 cr 0 ctr 0 -> taken
	LI32 r0, Lc345
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 16, 22
Lc346:	li r10, 1
Lc345:	mflr r12
	mfctr r11
	LI32 r13, Lc346
	CHECK 599, r10, 0
	CHECK 600, r11, 0xFFFFFFFF
	CHECK_REG 601, r12, r13
	//bo 16 cr 0 ctr 1 -> not taken
	LI32 r0, Lc347
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 16, 22
Lc348:	li r10, 1
Lc347:	mflr r12
	mfctr r11
	LI32 r13, Lc348
	CHECK 602, r10, 1
	CHECK 603, r11, 0x0
	CHECK_REG 604, r12, r13
	//bo 16 cr 1 ctr 0 -> taken
	LI32 r0, Lc349
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 16, 22
Lc350:	li r10, 1
Lc349:	mflr r12
	mfctr r11
	LI32 r13, Lc350
	CHECK 605, r10, 0
	CHECK 606, r11, 0xFFFFFFFF
	CHECK_REG 607, r12, r13
	//bo 16 cr 1 ctr 1 -> not taken
	LI32 r0, Lc351
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 16, 22
Lc352:	li r10, 1
Lc351:	mflr r12
	mfctr r11
	LI32 r13, Lc352
	CHECK 608, r10, 1
	CHECK 609, r11, 0x0
	CHECK_REG 610, r12, r13
	//bo 17 cr 0 ctr 0 -> taken
	LI32 r0, Lc353
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 17, 22
Lc354:	li r10, 1
Lc353:	mflr r12
	mfctr r11
	LI32 r13, Lc354
	CHECK 611, r10, 0
	CHECK 612, r11, 0xFFFFFFFF
	CHECK_REG 613, r12, r13
	//bo 17 cr 0 ctr 1 -> not taken
	LI32 r0, Lc355
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 17, 22
Lc356:	li r10, 1
Lc355:	mflr r12
	mfctr r11
	LI32 r13, Lc356
	CHECK 614, r10, 1
	CHECK 615, r11, 0x0
	CHECK_REG 616, r12, r13
	//bo 17 cr 1 ctr 0 -> taken
	LI32 r0, Lc357
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 17, 22
Lc358:	li r10, 1
Lc357:	mflr r12
	mfctr r11
	LI32 r13, Lc358
	CHECK 617, r10, 0
	CHECK 618, r11, 0xFFFFFFFF
	CHECK_REG 619, r12, r13
	//bo 17 cr 1 ctr 1 -> not taken
	LI32 r0, Lc359
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 17, 22
Lc360:	li r10, 1
Lc359:	mflr r12
	mfctr r11
	LI32 r13, Lc360
	CHECK 620, r10, 1
	CHECK 621, r11, 0x0
	CHECK_REG 622, r12, r13
	//bo 18 cr 0 ctr 0 -> not taken
	LI32 r0, Lc361
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 18, 22
Lc362:	li r10, 1
Lc361:	mflr r12
	mfctr r11
	LI32 r13, Lc362
	CHECK 623, r10, 1
	CHECK 624, r11, 0xFFFFFFFF
	CHECK_REG 625, r12, r13
	//bo 18 cr 0 ctr 1 -> taken
	LI32 r0, Lc363
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 18, 22
Lc364:	li r10, 1
Lc363:	mflr r12
	mfctr r11
	LI32 r13, Lc364
	CHECK 626, r10, 0
	CHECK 627, r11, 0x0
	CHECK_REG 628, r12, r13
	//bo 18 cr 1 ctr 0 -> not taken
	LI32 r0, Lc365
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 18, 22
Lc366:	li r10, 1
Lc365:	mflr r12
	mfctr r11
	LI32 r13, Lc366
	CHECK 629, r10, 1
	CHECK 630, r11, 0xFFFFFFFF
	CHECK_REG 631, r12, r13
	//bo 18 cr 1 ctr 1 -> taken
	LI32 r0, Lc367
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 18, 22
Lc368:	li r10, 1
Lc367:	mflr r12
	mfctr r11
	LI32 r13, Lc368
	CHECK 632, r10, 0
	CHECK 633, r11, 0x0
	CHECK_REG 634, r12, r13
	//bo 19 cr 0 ctr 0 -> not taken
	LI32 r0, Lc369
	mtlr r0
	li r0, 0
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 19, 22
Lc370:	li r10, 1
Lc369:	mflr r12
	mfctr r11
	LI32 r13, Lc370
	CHECK 635, r10, 1
	CHECK 636, r11, 0xFFFFFFFF
	CHECK_REG 637, r12, r13
	//bo 19 cr 0 ctr 1 -> taken
	LI32 r0, Lc371
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 19, 22
Lc372:	li r10, 1
Lc371:	mflr r12
	mfctr r11
	LI32 r13, Lc372
	CHECK 638, r10, 0
	CHECK 639, r11, 0x0
	CHECK_REG 640, r12, r13
	//bo 19 cr 1 ctr 0 -> not taken
	LI32 r0, Lc373
	mtlr r0
	li r0, 0
	mtctr r0
	crset 22
	li r10, 0
	bclrl 19, 22
Lc374:	li r10, 1
Lc373:	mflr r12
	mfctr r11
	LI32 r13, Lc374
	CHECK 641, r10, 1
	CHECK 642, r11, 0xFFFFFFFF
	CHECK_REG 643, r12, r13
	//bo 19 cr 1 ctr 1 -> taken
	LI32 r0, Lc375
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 19, 22
Lc376:	li r10, 1
Lc375:	mflr r12
	mfctr r11
	LI32 r13, Lc376
	CHECK 644, r10, 0
	CHECK 645, r11, 0x0
	CHECK_REG 646, r12, r13
	//bo 4 cr 0 ctr 1 -> taken
	LI32 r0, Lc377
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 4, 22
Lc378:	li r10, 1
Lc377:	mflr r12
	mfctr r11
	LI32 r13, Lc378
	CHECK 647, r10, 0
	CHECK 648, r11, 0x1
	CHECK_REG 649, r12, r13
	//bo 4 cr 1 ctr 1 -> not taken
	LI32 r0, Lc379
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 4, 22
Lc380:	li r10, 1
Lc379:	mflr r12
	mfctr r11
	LI32 r13, Lc380
	CHECK 650, r10, 1
	CHECK 651, r11, 0x1
	CHECK_REG 652, r12, r13
	//bo 5 cr 0 ctr 1 -> taken
	LI32 r0, Lc381
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 5, 22
Lc382:	li r10, 1
Lc381:	mflr r12
	mfctr r11
	LI32 r13, Lc382
	CHECK 653, r10, 0
	CHECK 654, r11, 0x1
	CHECK_REG 655, r12, r13
	//bo 5 cr 1 ctr 1 -> not taken
	LI32 r0, Lc383
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 5, 22
Lc384:	li r10, 1
Lc383:	mflr r12
	mfctr r11
	LI32 r13, Lc384
	CHECK 656, r10, 1
	CHECK 657, r11, 0x1
	CHECK_REG 658, r12, r13
	//bo 12 cr 0 ctr 1 -> not taken
	LI32 r0, Lc385
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 12, 22
Lc386:	li r10, 1
Lc385:	mflr r12
	mfctr r11
	LI32 r13, Lc386
	CHECK 659, r10, 1
	CHECK 660, r11, 0x1
	CHECK_REG 661, r12, r13
	//bo 12 cr 1 ctr 1 -> taken
	LI32 r0, Lc387
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 12, 22
Lc388:	li r10, 1
Lc387:	mflr r12
	mfctr r11
	LI32 r13, Lc388
	CHECK 662, r10, 0
	CHECK 663, r11, 0x1
	CHECK_REG 664, r12, r13
	//bo 13 cr 0 ctr 1 -> not taken
	LI32 r0, Lc389
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 13, 22
Lc390:	li r10, 1
Lc389:	mflr r12
	mfctr r11
	LI32 r13, Lc390
	CHECK 665, r10, 1
	CHECK 666, r11, 0x1
	CHECK_REG 667, r12, r13
	//bo 13 cr 1 ctr 1 -> taken
	LI32 r0, Lc391
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 13, 22
Lc392:	li r10, 1
Lc391:	mflr r12
	mfctr r11
	LI32 r13, Lc392
	CHECK 668, r10, 0
	CHECK 669, r11, 0x1
	CHECK_REG 670, r12, r13
	//bo 20 cr 0 ctr 1 -> taken
	LI32 r0, Lc393
	mtlr r0
	li r0, 1
	mtctr r0
	crclr 22
	li r10, 0
	bclrl 20, 22
Lc394:	li r10, 1
Lc393:	mflr r12
	mfctr r11
	LI32 r13, Lc394
	CHECK 671, r10, 0
	CHECK 672, r11, 0x1
	CHECK_REG 673, r12, r13
	//bo 20 cr 1 ctr 1 -> taken
	LI32 r0, Lc395
	mtlr r0
	li r0, 1
	mtctr r0
	crset 22
	li r10, 0
	bclrl 20, 22
Lc396:	li r10, 1
Lc395:	mflr r12
	mfctr r11
	LI32 r13, Lc396
	CHECK 674, r10, 0
	CHECK 675, r11, 0x1
	CHECK_REG 676, r12, r13

	//bcctr / bcctrl , bo[2]=1 forms only , ctr unchanged
	//bo 4 cr 0 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc397+0
	mtctr r14
	crclr 22
	li r10, 0
	bcctr 4, 22
Lc398:	li r10, 1
Lc397:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 677, r10, 0
	CHECK_REG 678, r11, r14
	CHECK_REG 679, r12, r13
	//bo 4 cr 0 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc399+1
	mtctr r14
	crclr 22
	li r10, 0
	bcctrl 4, 22
Lc400:	li r10, 1
Lc399:	mflr r12
	mfctr r11
	LI32 r13, Lc400
	CHECK 680, r10, 0
	CHECK_REG 681, r11, r14
	CHECK_REG 682, r12, r13
	//bo 4 cr 1 lk 0 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc401+1
	mtctr r14
	crset 22
	li r10, 0
	bcctr 4, 22
Lc402:	li r10, 1
Lc401:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 683, r10, 1
	CHECK_REG 684, r11, r14
	CHECK_REG 685, r12, r13
	//bo 4 cr 1 lk 1 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc403+2
	mtctr r14
	crset 22
	li r10, 0
	bcctrl 4, 22
Lc404:	li r10, 1
Lc403:	mflr r12
	mfctr r11
	LI32 r13, Lc404
	CHECK 686, r10, 1
	CHECK_REG 687, r11, r14
	CHECK_REG 688, r12, r13
	//bo 5 cr 0 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc405+2
	mtctr r14
	crclr 22
	li r10, 0
	bcctr 5, 22
Lc406:	li r10, 1
Lc405:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 689, r10, 0
	CHECK_REG 690, r11, r14
	CHECK_REG 691, r12, r13
	//bo 5 cr 0 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc407+3
	mtctr r14
	crclr 22
	li r10, 0
	bcctrl 5, 22
Lc408:	li r10, 1
Lc407:	mflr r12
	mfctr r11
	LI32 r13, Lc408
	CHECK 692, r10, 0
	CHECK_REG 693, r11, r14
	CHECK_REG 694, r12, r13
	//bo 5 cr 1 lk 0 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc409+3
	mtctr r14
	crset 22
	li r10, 0
	bcctr 5, 22
Lc410:	li r10, 1
Lc409:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 695, r10, 1
	CHECK_REG 696, r11, r14
	CHECK_REG 697, r12, r13
	//bo 5 cr 1 lk 1 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc411+0
	mtctr r14
	crset 22
	li r10, 0
	bcctrl 5, 22
Lc412:	li r10, 1
Lc411:	mflr r12
	mfctr r11
	LI32 r13, Lc412
	CHECK 698, r10, 1
	CHECK_REG 699, r11, r14
	CHECK_REG 700, r12, r13
	//bo 12 cr 0 lk 0 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc413+0
	mtctr r14
	crclr 22
	li r10, 0
	bcctr 12, 22
Lc414:	li r10, 1
Lc413:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 701, r10, 1
	CHECK_REG 702, r11, r14
	CHECK_REG 703, r12, r13
	//bo 12 cr 0 lk 1 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc415+1
	mtctr r14
	crclr 22
	li r10, 0
	bcctrl 12, 22
Lc416:	li r10, 1
Lc415:	mflr r12
	mfctr r11
	LI32 r13, Lc416
	CHECK 704, r10, 1
	CHECK_REG 705, r11, r14
	CHECK_REG 706, r12, r13
	//bo 12 cr 1 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc417+1
	mtctr r14
	crset 22
	li r10, 0
	bcctr 12, 22
Lc418:	li r10, 1
Lc417:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 707, r10, 0
	CHECK_REG 708, r11, r14
	CHECK_REG 709, r12, r13
	//bo 12 cr 1 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc419+2
	mtctr r14
	crset 22
	li r10, 0
	bcctrl 12, 22
Lc420:	li r10, 1
Lc419:	mflr r12
	mfctr r11
	LI32 r13, Lc420
	CHECK 710, r10, 0
	CHECK_REG 711, r11, r14
	CHECK_REG 712, r12, r13
	//bo 13 cr 0 lk 0 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc421+2
	mtctr r14
	crclr 22
	li r10, 0
	bcctr 13, 22
Lc422:	li r10, 1
Lc421:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 713, r10, 1
	CHECK_REG 714, r11, r14
	CHECK_REG 715, r12, r13
	//bo 13 cr 0 lk 1 -> not taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc423+3
	mtctr r14
	crclr 22
	li r10, 0
	bcctrl 13, 22
Lc424:	li r10, 1
Lc423:	mflr r12
	mfctr r11
	LI32 r13, Lc424
	CHECK 716, r10, 1
	CHECK_REG 717, r11, r14
	CHECK_REG 718, r12, r13
	//bo 13 cr 1 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc425+3
	mtctr r14
	crset 22
	li r10, 0
	bcctr 13, 22
Lc426:	li r10, 1
Lc425:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 719, r10, 0
	CHECK_REG 720, r11, r14
	CHECK_REG 721, r12, r13
	//bo 13 cr 1 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc427+0
	mtctr r14
	crset 22
	li r10, 0
	bcctrl 13, 22
Lc428:	li r10, 1
Lc427:	mflr r12
	mfctr r11
	LI32 r13, Lc428
	CHECK 722, r10, 0
	CHECK_REG 723, r11, r14
	CHECK_REG 724, r12, r13
	//bo 20 cr 0 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc429+0
	mtctr r14
	crclr 22
	li r10, 0
	bcctr 20, 22
Lc430:	li r10, 1
Lc429:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 725, r10, 0
	CHECK_REG 726, r11, r14
	CHECK_REG 727, r12, r13
	//bo 20 cr 0 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc431+1
	mtctr r14
	crclr 22
	li r10, 0
	bcctrl 20, 22
Lc432:	li r10, 1
Lc431:	mflr r12
	mfctr r11
	LI32 r13, Lc432
	CHECK 728, r10, 0
	CHECK_REG 729, r11, r14
	CHECK_REG 730, r12, r13
	//bo 20 cr 1 lk 0 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc433+1
	mtctr r14
	crset 22
	li r10, 0
	bcctr 20, 22
Lc434:	li r10, 1
Lc433:	mflr r12
	mfctr r11
	LI32 r13, 0x55AA
	CHECK 731, r10, 0
	CHECK_REG 732, r11, r14
	CHECK_REG 733, r12, r13
	//bo 20 cr 1 lk 1 -> taken
	LI32 r0, 0x55AA
	mtlr r0
	LI32 r14, Lc435+2
	mtctr r14
	crset 22
	li r10, 0
	bcctrl 20, 22
Lc436:	li r10, 1
Lc435:	mflr r12
	mfctr r11
	LI32 r13, Lc436
	CHECK 734, r10, 0
	CHECK_REG 735, r11, r14
	CHECK_REG 736, r12, r13

	TEST_END
