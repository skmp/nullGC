//exi channel 0 , device 1 (the ipl chip) : rtc , sram over dma and immediate transfers , transfer
//timing against the time base , transfer complete interrupt through the pi , uart text
//no oracle (gc hardware) , expected values from public exi/ipl descriptions (yagcd) :
//  csr : bit 0/1 device int enable/status , 2/3 transfer complete enable/status (status bits are
//  write 1 to clear) , 4-6 clock (1 mhz << n) , 7-9 chip select per device
//  cr : bit 0 start (reads 1 until done) , 1 dma , 2-3 read/write/both , 4-5 immediate length - 1
//  the ipl chip takes a 32 bit command after select : bit 31 write , address << 6 ,
//  rtc at 0x800000 (cmd 0x20000000) , sram at 0x800004 (0x20000100) , uart at 0x800400 (0xA0010000)
//  sram checksum : 16 bit sum of the halfwords at 0x0C-0x13 at 0x00 , sum of their complements at 0x02
//  wire time : 8 clocks a byte , the time base runs at bus/4 = 40.5 mhz
//real hardware notes : the rtc checks (17/18) holds only w/ nullGC --rtc ; a bad sram checksum
//on the console fails 6/7
//ngc-no-oracle
//ngc-args: --rtc 123456789
//ngc-expect-stdout: exi_ipl uart ok
#include "test.h"

#define EXI0 0xCC006800
#define CSR 0x00
#define MAR 0x04
#define LEN 0x08
#define CR 0x0C
#define DATA 0x10
#define CLK8 0x30
#define CS1 0x100
#define TCMSK 0x04
#define TCINT 0x08
#define CR_W4 0x35	//start , write , 4 bytes
#define CR_R4 0x31	//start , read , 4 bytes
#define CR_DMAR 0x03	//start , dma , read
#define PI 0xCC003000
#define PI_EXI 0x10
#define RTC_SET 123456789

	T_EXC_STUB 0x500

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, EXI0
	LI32 r30, PI
	T_EXC_ARM 0x500

	//select at 8 mhz , a 4 byte command : transfer complete latched , acked by writing 1
	li r9, CLK8 | CS1
	stw r9, CSR(r31)
	lwz r9, CSR(r31)
	andi. r9, r9, 0x3FF
	CHECK 1, r9, CLK8 | CS1
	LI32 r3, 0x20000100
	li r4, CR_W4
	bl exi_imm
	lwz r9, CR(r31)
	CHECK 2, r9, CR_W4 - 1
	lwz r9, CSR(r31)
	andi. r9, r9, TCINT
	CHECK 3, r9, TCINT
	li r9, CLK8 | CS1 | TCINT
	stw r9, CSR(r31)
	lwz r9, CSR(r31)
	andi. r9, r9, TCINT
	CHECK 4, r9, 0

	//sram , 64 bytes by dma , timed
	LI32 r20, sram_dma
	dcbf 0, r20
	li r9, 32
	dcbf r9, r20
	sync
	clrlwi r9, r20, 3
	stw r9, MAR(r31)
	li r9, 64
	stw r9, LEN(r31)
	mftb r21
	li r9, CR_DMAR
	stw r9, CR(r31)
1:	lwz r9, CR(r31)
	andi. r9, r9, 1
	bne 1b
	mftb r22
	li r9, CLK8
	stw r9, CSR(r31)
	dcbi 0, r20
	li r9, 32
	dcbi r9, r20
	sync
	//64 bytes at 8 mhz = 64 us = 2592 tb ticks
	subf r22, r21, r22
	li r9, 0
	cmplwi r22, 2500
	blt 2f
	cmplwi r22, 2592 * 4
	bgt 2f
	li r9, 1
2:	CHECK 5, r9, 1

	//checksums
	li r10, 0
	li r11, 0
	li r12, 0x0C
3:	lhzx r9, r20, r12
	add r10, r10, r9
	not r9, r9
	clrlwi r9, r9, 16
	add r11, r11, r9
	addi r12, r12, 2
	cmpwi r12, 0x14
	blt 3b
	clrlwi r10, r10, 16
	clrlwi r11, r11, 16
	lhz r9, 0(r20)
	CHECK_REG 6, r9, r10
	lhz r9, 2(r20)
	CHECK_REG 7, r9, r11

	//the same 64 bytes by 16 immediate reads , the first one timed
	li r9, CLK8 | CS1
	stw r9, CSR(r31)
	LI32 r3, 0x20000100
	li r4, CR_W4
	bl exi_imm
	mftb r21
	li r4, CR_R4
	bl exi_imm
	mftb r22
	lwz r9, 0(r20)
	CHECK_REG 8, r3, r9
	//4 bytes at 8 mhz = 4 us = 162 ticks
	subf r22, r21, r22
	li r9, 0
	cmplwi r22, 150
	blt 4f
	cmplwi r22, 162 * 4
	bgt 4f
	li r9, 1
4:	CHECK 9, r9, 1
	li r10, 0
	li r12, 4
5:	li r4, CR_R4
	bl exi_imm
	lwzx r9, r20, r12
	cmpw r3, r9
	beq 6f
	addi r10, r10, 1
6:	addi r12, r12, 4
	cmpwi r12, 64
	blt 5b
	CHECK 10, r10, 0
	li r9, CLK8
	stw r9, CSR(r31)

	//transfer complete interrupt : enabled , unmasked in the pi , ee off : pending , not taken
	li r9, PI_EXI
	stw r9, 4(r30)
	li r9, CLK8 | CS1 | TCMSK | TCINT
	stw r9, CSR(r31)
	lwz r9, 0(r30)
	andi. r9, r9, PI_EXI
	CHECK 11, r9, 0
	LI32 r3, 0x20000000
	li r4, CR_W4
	bl exi_imm
	lwz r9, 0(r30)
	andi. r9, r9, PI_EXI
	CHECK 12, r9, PI_EXI
	T_EXC_COUNT r9, 0x500
	CHECK 13, r9, 0
	//ee on : taken
	T_EE_ON
	nop
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 14, r9, 1
	//ack at the exi : the line drops , ee on takes nothing more
	li r9, CLK8 | CS1 | TCMSK | TCINT
	stw r9, CSR(r31)
	lwz r9, 0(r30)
	andi. r9, r9, PI_EXI
	CHECK 15, r9, 0
	T_EE_ON
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 16, r9, 1
	T_EE_OFF
	li r9, 0
	stw r9, 4(r30)
	li r9, CLK8 | CS1
	stw r9, CSR(r31)

	//rtc (the command went out above) : --rtc , maybe a second later
	li r4, CR_R4
	bl exi_imm
	mr r9, r3
	LI32 r10, RTC_SET
	subf r9, r10, r9
	li r10, 0
	cmplwi r9, 1
	bgt 7f
	li r10, 1
7:	CHECK 17, r10, 1
	//reads again after a reselect
	li r9, CLK8
	stw r9, CSR(r31)
	li r9, CLK8 | CS1
	stw r9, CSR(r31)
	LI32 r3, 0x20000000
	li r4, CR_W4
	bl exi_imm
	li r4, CR_R4
	bl exi_imm
	LI32 r10, RTC_SET
	subf r9, r10, r3
	li r10, 0
	cmplwi r9, 1
	bgt 8f
	li r10, 1
8:	CHECK 18, r10, 1
	li r9, CLK8
	stw r9, CSR(r31)

	//uart : a line of text
	li r9, CLK8 | CS1
	stw r9, CSR(r31)
	LI32 r3, 0xA0010000
	li r4, CR_W4
	bl exi_imm
	LI32 r20, uart_msg
	li r12, 0
9:	lwzx r3, r20, r12
	li r4, CR_W4
	bl exi_imm
	addi r12, r12, 4
	cmpwi r12, 16
	blt 9b
	//deselected , complete acked
	li r9, TCINT
	stw r9, CSR(r31)
	lwz r9, CSR(r31)
	andi. r9, r9, 0x3FF
	CHECK 19, r9, 0

	TEST_END

//r3 data , r4 cr : one immediate transfer on ch0 , waits , r3 = data after it , clobbers r0
exi_imm:
	stw r3, DATA(r31)
	stw r4, CR(r31)
1:	lwz r0, CR(r31)
	andi. r0, r0, 1
	bne 1b
	lwz r3, DATA(r31)
	blr

	.section .rodata
	.balign 4
uart_msg:
	.ascii "exi_ipl uart ok\n"

	.section .bss
	.balign 32
sram_dma:
	.space 64
