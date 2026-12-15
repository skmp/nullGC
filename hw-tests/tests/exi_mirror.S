//exi registers repeat every 0x40 over the block : csr/mar/cr read and written through the mirrors ,
//a transfer's tstart polled through 0x8C (ch0 cr + 0x80) like libogc2's EXI_Sync does
//no oracle (gc hardware) , register layout from public exi descriptions (yagcd) ; the mirror itself is
//not in them , libogc2 relies on it (EXI_Sync reads _exiReg[7+ch][0])
//real hardware notes : libogc2 only shows the +0x80 alias (0x8C , 0xA0 , 0xB4) , which a 0x40 and a 0x80 period
//both give ; the 0x40 period (checks 1 and 3 , +0x40 and +0x3C0) is nullGC's choice (3 x 0x14 fits in 0x40)
//ngc-no-oracle
#include "test.h"

#define EXI0 0xCC006800
#define CSR 0x00
#define MAR 0x04
#define CR 0x0C
#define DATA 0x10
#define CH2 0x28
#define CS1 0x100
#define TCINT 0x08
#define CR_W4 0x35	//start , write , 4 bytes

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, EXI0

	//ch0 csr at +0x40 , ch2 mar written at +0x80 , read at +0 and +0x3C0
	li r9, CS1
	stw r9, CSR(r31)
	lwz r10, CSR + 0x40(r31)
	andi. r10, r10, 0x3FF
	CHECK 1, r10, CS1
	lwz r20, CH2 + MAR(r31)
	LI32 r9, 0x00123460
	stw r9, CH2 + MAR + 0x80(r31)
	lwz r10, CH2 + MAR(r31)
	CHECK 2, r10, 0x00123460
	lwz r10, CH2 + MAR + 0x3C0(r31)
	CHECK 3, r10, 0x00123460
	stw r20, CH2 + MAR(r31)

	//sram read command at 1 mhz (32 us) : busy through the mirror right after the start , then done
	LI32 r9, 0x20000100
	stw r9, DATA(r31)
	li r9, CR_W4
	stw r9, CR(r31)
	lwz r10, CR + 0x80(r31)
	CHECK 4, r10, CR_W4
	LI32 r0, 1000000
	mtctr r0
1:	lwz r10, CR + 0x80(r31)
	andi. r0, r10, 1
	beq 2f
	bdnz 1b
2:	CHECK 5, r10, CR_W4 - 1
	lwz r10, CSR(r31)
	andi. r10, r10, TCINT
	CHECK 6, r10, TCINT

	//deselect , ack through the mirror
	li r9, TCINT
	stw r9, CSR + 0x40(r31)
	lwz r10, CSR(r31)
	andi. r10, r10, 0x3FF
	CHECK 7, r10, 0

	TEST_END
