//usb gecko in memory card slot b (exi channel 1 , device 0) , nullGC --usbgecko
//protocol as homebrew drives it (public usb gecko descriptions) : each command is one 16 bit
//read/write immediate transfer , top nibble = command , the reply comes back in the same bits
//  0x9000 identify -> 0x0470 , 0xC000 tx ready -> bit 10 , 0xD000 rx pending -> bit 10 ,
//  0xA000 receive -> bit 11 + the byte , 0xB0n0 send byte n -> bit 10 when taken
//the text goes to nullGC's stdout , the harness matches it
//real hardware notes : needs a usb gecko in slot b , checks 3/4 assume nothing is sent from the pc
//ngc-no-oracle
//ngc-args: --usbgecko
//ngc-expect-stdout: exi_gecko: hello from slot b
#include "test.h"

#define EXI1 0xCC006814
#define CSR 0x00
#define CR 0x0C
#define DATA 0x10
#define CLK32 0x50
#define CS0 0x80
#define EXT 0x1000
#define CR_RW2 0x19	//start , read+write , 2 bytes

	TEST_BEGIN

	LI32 r31, EXI1
	//something sits in the slot
	lwz r9, CSR(r31)
	andi. r9, r9, EXT
	CHECK 1, r9, EXT
	li r9, CLK32 | CS0
	stw r9, CSR(r31)

	//identify
	LI32 r3, 0x90000000
	bl gk
	CHECK 2, r3, 0x04700000
	//nothing to receive
	LI32 r3, 0xD0000000
	bl gk
	rlwinm r9, r3, 0, 5, 5
	CHECK 3, r9, 0
	LI32 r3, 0xA0000000
	bl gk
	rlwinm r9, r3, 0, 4, 4
	CHECK 4, r9, 0

	//send the message , each byte : wait for tx ready , send , count the ones taken
	LI32 r20, msg
	li r21, 0
	li r22, 0
1:	lbzx r23, r20, r21
	cmpwi r23, 0
	beq 3f
2:	LI32 r3, 0xC0000000
	bl gk
	rlwinm. r3, r3, 0, 5, 5
	beq 2b
	slwi r3, r23, 20
	oris r3, r3, 0xB000
	bl gk
	rlwinm r3, r3, 0, 5, 5
	cmpwi r3, 0
	beq 4f
	addi r22, r22, 1
4:	addi r21, r21, 1
	b 1b
3:	CHECK_REG 5, r22, r21

	li r9, 0
	stw r9, CSR(r31)

	TEST_END

//r3 : the command (high 16 bits) , one 2 byte read/write transfer , r3 = the reply , clobbers r0
gk:
	stw r3, DATA(r31)
	li r0, CR_RW2
	stw r0, CR(r31)
1:	lwz r0, CR(r31)
	andi. r0, r0, 1
	bne 1b
	lwz r3, DATA(r31)
	blr

	.section .rodata
msg:
	.asciz "exi_gecko: hello from slot b\n"
