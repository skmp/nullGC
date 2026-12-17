//thermal assist unit : thrm1/thrm2 threshold compares w/ thrm3.e on , tin/tiv read only
//no oracle (supervisor , gekko) , expected values from the 750cl user manual (thrm1-3) :
//  thrm1/2 : bit 0 tin (crossed , valid w/ tiv) , 1 tiv (compare done) , 2-8 threshold (degrees c) ,
//  29 tid (0 : tin when above the threshold , 1 : below) , 30 tie , 31 v (valid)
//  thrm3 : 18-30 sitv (sample interval) , 31 e (tau on)
//libogc2's SYS_GetCoreTemperature binary searches the threshold this way and spins until tiv (swiss's
//title bar , the draw thread hung w/ tiv never set)
//real hardware notes : 1-5 hold for any die between 1 and 126 c , 6/7 only w/ nullGC's 40 c
//ngc-no-oracle
#include "test.h"

#define V 0x00000001
#define TID 0x00000004
#define TIV 0x40000000
#define TIN 0x80000000
#define THR(c) ((c) << 23)
//broadway has the registers but no sensor : tiv comes , tin stays 0 (measured on a wii) . the gamecube values
//stay what the other runs expect
#ifdef NGC_HW_WII
#define HOT 0
#else
#define HOT TIN
#endif
#define E_SITV 0x3E81	//e , sitv 8000 cycles

	.macro CMP_THRM id, n, val, tin
	LI32 r9, \val
	mtspr \n, r9
	bl tau_wait_\n
	rlwinm r10, r9, 0, 0, 0
	CHECK \id, r10, \tin
	.endm

	TEST_BEGIN

	//ee off , thrm1-3 saved
	mfmsr r31
	rlwinm r31, r31, 0, 17, 15
	mtmsr r31
	isync
	mfspr r20, 1020
	mfspr r21, 1021
	mfspr r22, 1022

	//tau off : tin/tiv aren't writable
	li r9, 0
	mtspr 1022, r9
	LI32 r9, TIN | TIV
	mtspr 1021, r9
	mfspr r10, 1021
	CHECK 1, r10, 0

	//on : 0 c is below any die , 126 c above
	li r9, E_SITV
	mtspr 1022, r9
	CMP_THRM 2, 1021, THR(0) | V, HOT
	CMP_THRM 3, 1021, THR(126) | V, 0
	CMP_THRM 4, 1021, THR(126) | TID | V, HOT
	CMP_THRM 5, 1020, THR(0) | TID | V, 0

	//nullGC's die : 40 c
	CMP_THRM 6, 1021, THR(39) | V, HOT
	CMP_THRM 7, 1021, THR(40) | V, 0

	mtspr 1020, r20
	mtspr 1021, r21
	mtspr 1022, r22
	isync

	TEST_END

//r9 = thrm1/2 once tiv is set (or after ~1m reads)
	.macro TAU_WAIT n
tau_wait_\n:
	LI32 r0, 1000000
	mtctr r0
1:	mfspr r9, \n
	andis. r0, r9, TIV@h
	bnelr
	bdnz 1b
	blr
	.endm

	TAU_WAIT 1020
	TAU_WAIT 1021
