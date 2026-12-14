//serial interface w/ a scripted standard controller on port 1 and one on port 2 (no input , origin never
//read) , ports 3/4 empty : COMCSR transfers (id , status , origin , no device , the time a transfer takes) ,
//SISR error bits , EXILK , out buffer copy (SISR WR) , polling into the in buffers , RDST/TC interrupts
//no oracle (gc hardware) , the scripted pads make it nullGC only , expected values from public si /
//controller protocol descriptions (yagcd and joybus write ups) :
//  joybus runs at 4 us a bit , a transfer of n bytes takes at least n*8*4 us (+ stop bits)
//  id reply 09 00 xx (standard pad w/ motor) , status 40 mm rr -> 8 bytes : b0 = get origin(5) start y x b a ,
//  b1 = 1(7) l r z up down right left , then stick x/y , mode 3 : c stick x/y , l , r
//  origin 41 -> 10 bytes : the neutral position , it clears the get origin bit
//  COMCSR : TCINT(31 , w1c) TCINTMSK(30) COMERR(29) RDSTINT(28) RDSTINTMSK(27) out len(22:16) in len(14:8)
//  channel(2:1) TSTART(0) ; SISR : a byte a channel (ch0 at 31:24) , RDST(5) WRST(4) NOREP(3) .. , WR(31)
//  SIPOLL : X lines(25:16) Y polls(15:8) EN(7:4) VBCPY(3:0) ; reading INBUFH clears RDST
//ngc-no-oracle
//ngc-args: --pads 2 --input "inline:0 p1 a+start+left 0x12 0x34 0x56 0x78 0x9a 0xbc/0 p2 b+z"
#include "test.h"

#define SI 0xCC006400
#define OUTBUF 0x00
#define INBUFH 0x04
#define INBUFL 0x08
#define CH 0x0C
#define POLL 0x30
#define COMCSR 0x34
#define SR 0x38
#define EXILK 0x3C
#define IO 0x80
#define PI 0xCC003000

#define TCINT 0x80000000
#define TCINTMSK 0x40000000
#define COMERR 0x20000000
#define RDSTINT 0x10000000
#define RDSTINTMSK 0x08000000
#define TSTART 1
#define CSR(ch, olen, ilen) (((olen) << 16) | ((ilen) << 8) | ((ch) << 1) | TSTART)
#define TB_4US 162		//tb is 1/12 of the 486 mhz core clock : 40.5 mhz

	//waits (100 ms of tb at most) until SI[off] & mask is != 0 (WAIT_SET) or 0 (WAIT_CLR) , r9 = SI[off]
	.macro WAIT_SI off, mask, br
	mftb r20
1:	lwz r9, \off(r31)
	LI32 r21, \mask
	and. r21, r9, r21
	\br 2f
	mftb r22
	subf r22, r20, r22
	LI32 r21, 4050000
	cmplw r22, r21
	blt 1b
2:
	.endm

	.macro WAIT_EXC n
	mftb r20
1:	T_EXC_COUNT r9, 0x500
	cmpwi r9, \n
	bge 2f
	mftb r22
	subf r22, r20, r22
	LI32 r21, 4050000
	cmplw r22, r21
	blt 1b
2:
	.endm

	T_EXC_STUB 0x500

	TEST_BEGIN

	T_EE_OFF
	LI32 r31, SI
	LI32 r30, PI
	T_EXC_ARM 0x500
	li r9, 0
	stw r9, 4(r30)
	stw r9, POLL(r31)
	stw r9, COMCSR(r31)
	li r9, -1
	stw r9, SR(r31)

	//exilk : one bit
	li r9, -1
	stw r9, EXILK(r31)
	lwz r9, EXILK(r31)
	CHECK 1, r9, 0x80000000
	li r9, 0
	stw r9, EXILK(r31)
	lwz r9, EXILK(r31)
	CHECK 2, r9, 0

	//id on channel 0 : 1 byte out , 3 in , >= 32 bit times
	li r9, 0
	stw r9, IO(r31)
	LI32 r9, CSR(0, 1, 3)
	mftb r23
	stw r9, COMCSR(r31)
	WAIT_SI COMCSR, TSTART, beq
	mftb r24
	andis. r9, r9, (TCINT | COMERR) >> 16
	CHECK 3, r9, TCINT
	lwz r9, IO(r31)
	rlwinm r9, r9, 0, 0, 23
	CHECK 4, r9, 0x09000000
	subf r9, r23, r24
	cmplwi r9, 32 * TB_4US
	li r9, 0
	blt 5f
	li r9, 1
5:	CHECK 5, r9, 1
	subf r9, r23, r24
	cmplwi r9, 4 * 32 * TB_4US
	li r9, 0
	bgt 5f
	li r9, 1
5:	CHECK 6, r9, 1
	//tcint is write 1 to clear
	LI32 r9, TCINT
	stw r9, COMCSR(r31)
	lwz r9, COMCSR(r31)
	andis. r9, r9, TCINT >> 16
	CHECK 7, r9, 0

	//nothing on channel 2 : no reply , COMERR , SISR NOREP for ch2 , w1c
	li r9, 0
	stw r9, IO(r31)
	LI32 r9, CSR(2, 1, 3)
	stw r9, COMCSR(r31)
	WAIT_SI COMCSR, TSTART, beq
	andis. r9, r9, (TCINT | COMERR) >> 16
	CHECK 8, r9, TCINT | COMERR
	lwz r9, SR(r31)
	CHECK 9, r9, 0x00000800
	li r9, 0x0800
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 10, r9, 0

	//status , analog mode 3 , before the origin : get origin set , the script's buttons / axes
	LI32 r9, 0x40030000
	stw r9, IO(r31)
	LI32 r9, TCINT | CSR(0, 3, 8)
	stw r9, COMCSR(r31)
	WAIT_SI COMCSR, TSTART, beq
	andis. r9, r9, (TCINT | COMERR) >> 16
	CHECK 11, r9, TCINT
	lwz r9, IO(r31)
	CHECK 12, r9, 0x31811234
	lwz r9, IO + 4(r31)
	CHECK 13, r9, 0x56789ABC
	//the 8 bit lanes of the io buffer
	lbz r9, IO + 6(r31)
	CHECK 14, r9, 0x9A

	//origin : 10 bytes
	LI32 r9, 0x41000000
	stw r9, IO(r31)
	LI32 r9, TCINT | CSR(0, 1, 10)
	stw r9, COMCSR(r31)
	WAIT_SI COMCSR, TSTART, beq
	andis. r9, r9, (TCINT | COMERR) >> 16
	CHECK 15, r9, TCINT
	lwz r9, IO(r31)
	CHECK 16, r9, 0x00808080
	lwz r9, IO + 4(r31)
	CHECK 17, r9, 0x80800000
	lhz r9, IO + 8(r31)
	CHECK 18, r9, 0

	//status again : get origin gone
	LI32 r9, 0x40030000
	stw r9, IO(r31)
	LI32 r9, TCINT | CSR(0, 3, 8)
	stw r9, COMCSR(r31)
	WAIT_SI COMCSR, TSTART, beq
	lwz r9, IO(r31)
	CHECK 19, r9, 0x11811234

	//polling : out buffers WRST until SISR WR copies them
	LI32 r9, TCINT
	stw r9, COMCSR(r31)
	LI32 r9, 0x400300
	stw r9, OUTBUF(r31)
	stw r9, OUTBUF + CH(r31)
	lwz r9, SR(r31)
	CHECK 20, r9, 0x10100000
	lis r9, 0x8000
	stw r9, SR(r31)
	lwz r9, SR(r31)
	CHECK 21, r9, 0
	//ch0 + ch1 , every 7 lines , 32 times a field
	LI32 r9, (7 << 16) | (32 << 8) | 0xC0
	stw r9, POLL(r31)
	WAIT_SI SR, 0x20000000, bne
	rlwinm r9, r9, 0, 2, 2
	CHECK 22, r9, 0x20000000
	lwz r9, COMCSR(r31)
	andis. r9, r9, RDSTINT >> 16
	CHECK 23, r9, RDSTINT
	lwz r9, INBUFH(r31)
	CHECK 24, r9, 0x11811234
	lwz r9, INBUFL(r31)
	CHECK 25, r9, 0x56789ABC
	WAIT_SI SR, 0x00200000, bne
	lwz r9, INBUFH + CH(r31)
	CHECK 26, r9, 0x22908080
	lwz r9, INBUFL + CH(r31)
	CHECK 27, r9, 0x80800000

	//rdst interrupt : pi si bit (3) , exception , acked by stopping the polls and reading INBUFH
	LI32 r9, RDSTINTMSK
	stw r9, COMCSR(r31)
	li r9, 0x08
	stw r9, 4(r30)
	T_EE_ON
	WAIT_EXC 1
	CHECK 28, r9, 1
	lwz r9, 0(r30)
	andi. r9, r9, 0x08
	CHECK 29, r9, 0x08
	li r9, 0
	stw r9, POLL(r31)
	lwz r9, INBUFH(r31)
	lwz r9, INBUFH + CH(r31)
	lwz r9, 0(r30)
	andi. r9, r9, 0x08
	CHECK 30, r9, 0
	lwz r9, COMCSR(r31)
	andis. r9, r9, RDSTINT >> 16
	CHECK 31, r9, 0

	//tc interrupt
	li r9, 0
	stw r9, IO(r31)
	LI32 r9, TCINTMSK | CSR(0, 1, 3)
	stw r9, COMCSR(r31)
	T_EE_ON
	WAIT_EXC 2
	CHECK 32, r9, 2
	lwz r9, COMCSR(r31)
	andis. r9, r9, TCINT >> 16
	CHECK 33, r9, TCINT
	LI32 r9, TCINT
	stw r9, COMCSR(r31)
	lwz r9, 0(r30)
	andi. r9, r9, 0x08
	CHECK 34, r9, 0
	T_EE_ON
	nop
	T_EXC_COUNT r9, 0x500
	CHECK 35, r9, 2

	T_EE_OFF
	li r9, 0
	stw r9, 4(r30)
	stw r9, COMCSR(r31)

	TEST_END
