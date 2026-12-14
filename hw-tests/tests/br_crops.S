//cr logical ops , mcrf , mtcrf/mfcr , every op x all 4 input combos , aliased operands
//the whole cr is set w/ mtcrf 0xFF and read back w/ mfcr , so untouched bits are checked too
//generated , expected values from the ppc programming environments manual , qemu-ppc -cpu 750 agrees
#include "test.h"

	TEST_BEGIN

	//crand a=0 b=0
	LI32 r9, 0x226531F5
	mtcrf 0xFF, r9
	crand 4, 16, 7
	mfcr r10
	CHECK 1, r10, 0x226531F5
	//crand a=0 b=1
	LI32 r9, 0x7ED4D5F9
	mtcrf 0xFF, r9
	crand 28, 30, 24
	mfcr r10
	CHECK 2, r10, 0x7ED4D5F1
	//crand a=1 b=0
	LI32 r9, 0xCBE9C616
	mtcrf 0xFF, r9
	crand 13, 6, 31
	mfcr r10
	CHECK 3, r10, 0xCBE9C616
	//crand a=1 b=1
	LI32 r9, 0x8741C7B8
	mtcrf 0xFF, r9
	crand 24, 27, 0
	mfcr r10
	CHECK 4, r10, 0x8741C7B8
	//crand d=a=b
	LI32 r9, 0xB2221A58
	mtcrf 0xFF, r9
	crand 28, 28, 28
	mfcr r10
	CHECK 5, r10, 0xB2221A58
	//crand d=a
	LI32 r9, 0xB2221A58
	mtcrf 0xFF, r9
	crand 28, 28, 17
	mfcr r10
	CHECK 6, r10, 0xB2221A50
	//cror a=0 b=0
	LI32 r9, 0xB8B6D0FE
	mtcrf 0xFF, r9
	cror 14, 6, 20
	mfcr r10
	CHECK 7, r10, 0xB8B4D0FE
	//cror a=0 b=1
	LI32 r9, 0x07D4BEDC
	mtcrf 0xFF, r9
	cror 1, 0, 24
	mfcr r10
	CHECK 8, r10, 0x47D4BEDC
	//cror a=1 b=0
	LI32 r9, 0xAFBD67F9
	mtcrf 0xFF, r9
	cror 13, 27, 1
	mfcr r10
	CHECK 9, r10, 0xAFBD67F9
	//cror a=1 b=1
	LI32 r9, 0x8712B8BD
	mtcrf 0xFF, r9
	cror 14, 28, 31
	mfcr r10
	CHECK 10, r10, 0x8712B8BD
	//cror d=a=b
	LI32 r9, 0x8D88348A
	mtcrf 0xFF, r9
	cror 14, 14, 14
	mfcr r10
	CHECK 11, r10, 0x8D88348A
	//cror d=a
	LI32 r9, 0x8D88348A
	mtcrf 0xFF, r9
	cror 14, 14, 22
	mfcr r10
	CHECK 12, r10, 0x8D88348A
	//crxor a=0 b=0
	LI32 r9, 0x3B1A11DB
	mtcrf 0xFF, r9
	crxor 14, 29, 18
	mfcr r10
	CHECK 13, r10, 0x3B1811DB
	//crxor a=0 b=1
	LI32 r9, 0xEF2F89D9
	mtcrf 0xFF, r9
	crxor 1, 26, 6
	mfcr r10
	CHECK 14, r10, 0xEF2F89D9
	//crxor a=1 b=0
	LI32 r9, 0x2F978987
	mtcrf 0xFF, r9
	crxor 18, 7, 21
	mfcr r10
	CHECK 15, r10, 0x2F97A987
	//crxor a=1 b=1
	LI32 r9, 0xE54C7DD4
	mtcrf 0xFF, r9
	crxor 27, 12, 19
	mfcr r10
	CHECK 16, r10, 0xE54C7DC4
	//crxor d=a=b
	LI32 r9, 0x48BEAB13
	mtcrf 0xFF, r9
	crxor 31, 31, 31
	mfcr r10
	CHECK 17, r10, 0x48BEAB12
	//crxor d=a
	LI32 r9, 0x48BEAB13
	mtcrf 0xFF, r9
	crxor 31, 31, 25
	mfcr r10
	CHECK 18, r10, 0x48BEAB13
	//crnand a=0 b=0
	LI32 r9, 0x96C8DA19
	mtcrf 0xFF, r9
	crnand 2, 30, 15
	mfcr r10
	CHECK 19, r10, 0xB6C8DA19
	//crnand a=0 b=1
	LI32 r9, 0xBE7521CC
	mtcrf 0xFF, r9
	crnand 25, 26, 11
	mfcr r10
	CHECK 20, r10, 0xBE7521CC
	//crnand a=1 b=0
	LI32 r9, 0x5DFBD3D1
	mtcrf 0xFF, r9
	crnand 23, 5, 28
	mfcr r10
	CHECK 21, r10, 0x5DFBD3D1
	//crnand a=1 b=1
	LI32 r9, 0xA9EC0846
	mtcrf 0xFF, r9
	crnand 6, 10, 25
	mfcr r10
	CHECK 22, r10, 0xA9EC0846
	//crnand d=a=b
	LI32 r9, 0x5EDA92D8
	mtcrf 0xFF, r9
	crnand 31, 31, 31
	mfcr r10
	CHECK 23, r10, 0x5EDA92D9
	//crnand d=a
	LI32 r9, 0x5EDA92D8
	mtcrf 0xFF, r9
	crnand 31, 31, 1
	mfcr r10
	CHECK 24, r10, 0x5EDA92D9
	//crnor a=0 b=0
	LI32 r9, 0x78254D28
	mtcrf 0xFF, r9
	crnor 2, 19, 25
	mfcr r10
	CHECK 25, r10, 0x78254D28
	//crnor a=0 b=1
	LI32 r9, 0xA5AC06D8
	mtcrf 0xFF, r9
	crnor 10, 14, 0
	mfcr r10
	CHECK 26, r10, 0xA58C06D8
	//crnor a=1 b=0
	LI32 r9, 0xC543013D
	mtcrf 0xFF, r9
	crnor 12, 14, 25
	mfcr r10
	CHECK 27, r10, 0xC543013D
	//crnor a=1 b=1
	LI32 r9, 0x8386CA2D
	mtcrf 0xFF, r9
	crnor 22, 29, 17
	mfcr r10
	CHECK 28, r10, 0x8386C82D
	//crnor d=a=b
	LI32 r9, 0xA8C24D42
	mtcrf 0xFF, r9
	crnor 0, 0, 0
	mfcr r10
	CHECK 29, r10, 0x28C24D42
	//crnor d=a
	LI32 r9, 0xA8C24D42
	mtcrf 0xFF, r9
	crnor 0, 0, 24
	mfcr r10
	CHECK 30, r10, 0x28C24D42
	//creqv a=0 b=0
	LI32 r9, 0xC899A10B
	mtcrf 0xFF, r9
	creqv 8, 13, 27
	mfcr r10
	CHECK 31, r10, 0xC899A10B
	//creqv a=0 b=1
	LI32 r9, 0xF320CD55
	mtcrf 0xFF, r9
	creqv 3, 30, 23
	mfcr r10
	CHECK 32, r10, 0xE320CD55
	//creqv a=1 b=0
	LI32 r9, 0x91EB79FA
	mtcrf 0xFF, r9
	creqv 12, 26, 31
	mfcr r10
	CHECK 33, r10, 0x91E379FA
	//creqv a=1 b=1
	LI32 r9, 0xD037CDFF
	mtcrf 0xFF, r9
	creqv 22, 26, 0
	mfcr r10
	CHECK 34, r10, 0xD037CFFF
	//creqv d=a=b
	LI32 r9, 0x89D9BF02
	mtcrf 0xFF, r9
	creqv 21, 21, 21
	mfcr r10
	CHECK 35, r10, 0x89D9BF02
	//creqv d=a
	LI32 r9, 0x89D9BF02
	mtcrf 0xFF, r9
	creqv 21, 21, 29
	mfcr r10
	CHECK 36, r10, 0x89D9BB02
	//crandc a=0 b=0
	LI32 r9, 0x99801C04
	mtcrf 0xFF, r9
	crandc 1, 14, 11
	mfcr r10
	CHECK 37, r10, 0x99801C04
	//crandc a=0 b=1
	LI32 r9, 0x88FEDCD1
	mtcrf 0xFF, r9
	crandc 11, 5, 16
	mfcr r10
	CHECK 38, r10, 0x88EEDCD1
	//crandc a=1 b=0
	LI32 r9, 0x0C4F3DD6
	mtcrf 0xFF, r9
	crandc 4, 5, 1
	mfcr r10
	CHECK 39, r10, 0x0C4F3DD6
	//crandc a=1 b=1
	LI32 r9, 0x73F7FA8E
	mtcrf 0xFF, r9
	crandc 0, 17, 15
	mfcr r10
	CHECK 40, r10, 0x73F7FA8E
	//crandc d=a=b
	LI32 r9, 0x44C5B476
	mtcrf 0xFF, r9
	crandc 7, 7, 7
	mfcr r10
	CHECK 41, r10, 0x44C5B476
	//crandc d=a
	LI32 r9, 0x44C5B476
	mtcrf 0xFF, r9
	crandc 7, 7, 11
	mfcr r10
	CHECK 42, r10, 0x44C5B476
	//crorc a=0 b=0
	LI32 r9, 0x500C18C9
	mtcrf 0xFF, r9
	crorc 18, 4, 10
	mfcr r10
	CHECK 43, r10, 0x500C38C9
	//crorc a=0 b=1
	LI32 r9, 0x28DD77EB
	mtcrf 0xFF, r9
	crorc 16, 10, 17
	mfcr r10
	CHECK 44, r10, 0x28DD77EB
	//crorc a=1 b=0
	LI32 r9, 0xA5F09667
	mtcrf 0xFF, r9
	crorc 18, 29, 20
	mfcr r10
	CHECK 45, r10, 0xA5F0B667
	//crorc a=1 b=1
	LI32 r9, 0x7F1A355E
	mtcrf 0xFF, r9
	crorc 30, 7, 1
	mfcr r10
	CHECK 46, r10, 0x7F1A355E
	//crorc d=a=b
	LI32 r9, 0x4FDF8E1A
	mtcrf 0xFF, r9
	crorc 24, 24, 24
	mfcr r10
	CHECK 47, r10, 0x4FDF8E9A
	//crorc d=a
	LI32 r9, 0x4FDF8E1A
	mtcrf 0xFF, r9
	crorc 24, 24, 21
	mfcr r10
	CHECK 48, r10, 0x4FDF8E1A
	//mcrf cr0, cr7
	LI32 r9, 0x6BC15385
	mtcrf 0xFF, r9
	mcrf cr0, cr7
	mfcr r10
	CHECK 49, r10, 0x5BC15385
	//mcrf cr7, cr0
	LI32 r9, 0xCBD3F5E0
	mtcrf 0xFF, r9
	mcrf cr7, cr0
	mfcr r10
	CHECK 50, r10, 0xCBD3F5EC
	//mcrf cr3, cr3
	LI32 r9, 0x3023580C
	mtcrf 0xFF, r9
	mcrf cr3, cr3
	mfcr r10
	CHECK 51, r10, 0x3023580C
	//mcrf cr2, cr5
	LI32 r9, 0x4227DE21
	mtcrf 0xFF, r9
	mcrf cr2, cr5
	mfcr r10
	CHECK 52, r10, 0x42E7DE21
	//mcrf cr5, cr2
	LI32 r9, 0x1BD7CE73
	mtcrf 0xFF, r9
	mcrf cr5, cr2
	mfcr r10
	CHECK 53, r10, 0x1BD7CD73

	//mtcrf masks , cr starts as 0x00000000
	//mtcrf 0x00
	LI32 r9, 0x40E2A20A
	mtcrf 0xFF, r9
	LI32 r11, 0xE65A8149
	mtcrf 0x00, r11
	mfcr r10
	CHECK 54, r10, 0x40E2A20A
	//mtcrf 0x01
	LI32 r9, 0xBAEB41A5
	mtcrf 0xFF, r9
	LI32 r11, 0x8296F5EA
	mtcrf 0x01, r11
	mfcr r10
	CHECK 55, r10, 0xBAEB41AA
	//mtcrf 0x80
	LI32 r9, 0xFA0B8518
	mtcrf 0xFF, r9
	LI32 r11, 0x3586FCA7
	mtcrf 0x80, r11
	mfcr r10
	CHECK 56, r10, 0x3A0B8518
	//mtcrf 0x5A
	LI32 r9, 0xF72F2BB8
	mtcrf 0xFF, r9
	LI32 r11, 0x9B0BCA16
	mtcrf 0x5A, r11
	mfcr r10
	CHECK 57, r10, 0xFB2BCB18
	//mtcrf 0xA5
	LI32 r9, 0x6E80FA48
	mtcrf 0xFF, r9
	LI32 r11, 0xD12982E4
	mtcrf 0xA5, r11
	mfcr r10
	CHECK 58, r10, 0xDE20F244
	//mtcrf 0x0F
	LI32 r9, 0xF9BDDEA5
	mtcrf 0xFF, r9
	LI32 r11, 0x055455E8
	mtcrf 0x0F, r11
	mfcr r10
	CHECK 59, r10, 0xF9BD55E8
	//mtcrf 0xF0
	LI32 r9, 0x39B21C95
	mtcrf 0xFF, r9
	LI32 r11, 0x0492C4F5
	mtcrf 0xF0, r11
	mfcr r10
	CHECK 60, r10, 0x04921C95
	//mtcrf 0x3C
	LI32 r9, 0x65B675CD
	mtcrf 0xFF, r9
	LI32 r11, 0x257E8454
	mtcrf 0x3C, r11
	mfcr r10
	CHECK 61, r10, 0x657E84CD
	//mtcrf 0xFF
	LI32 r9, 0x090B20BB
	mtcrf 0xFF, r9
	LI32 r11, 0xB80599E9
	mtcrf 0xFF, r11
	mfcr r10
	CHECK 62, r10, 0xB80599E9

	TEST_END
