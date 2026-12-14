//nullGC hw-tests: result block layout and check macros
//included from both .S (macros) and .c (struct)
#ifndef NGC_TEST_H
#define NGC_TEST_H

#define T_MAGIC		0x4E474354	//'NGCT', written last
#define T_RESULT	0x80002000	//gc.ld puts t_result here, linux builds keep it in bss

//result block, all u32, big endian
#define T_R_MAGIC	0x00
#define T_R_TOTAL	0x04
#define T_R_PASSED	0x08
#define T_R_FAILED	0x0C
#define T_R_FIRST	0x10		//id of first failed check, 0 if none
#define T_R_LOG		0x20		//{id,actual,expected} for the first T_LOG_MAX failures
#define T_LOG_MAX	64
#define T_R_SIZE	(T_R_LOG+T_LOG_MAX*12)

#define T_ID_COUNT	9999		//checks executed != checks assembled (a branch skipped some)

//exception records written by T_EXC_STUB handlers, one per vector (vec>>8), all u32
#define T_EXC_REC	0x80002400
#define T_EXC_SLOT(vec)	(T_EXC_REC+((vec)>>8)*16)
#define T_X_COUNT	0x00		//times taken
#define T_X_SRR0	0x04		//last srr0
#define T_X_SRR1	0x08		//last srr1
#define T_X_TBL		0x0C		//tbl when it was taken

#define T_MSR_EE	0x8000

#ifdef __ASSEMBLER__

//r3-r8, lr and cr0 are clobbered by every check, keep test values in r9-r31

	.macro LI32 reg, val
	lis \reg, (\val)@h
	ori \reg, \reg, (\val)@l
	.endm

	.macro TEST_BEGIN
	.text
	.globl test_body
test_body:
	.set t_count, 0
	.endm

	.macro TEST_END
	lis r6, t_result@ha
	addi r6, r6, t_result@l
	lwz r3, T_R_TOTAL(r6)
	li r4, t_count
	li r5, T_ID_COUNT
	bl t_check
	b t_finish
	.endm

	//r3 holds the value
	.macro T_CMP id, val
	LI32 r4, \val
	li r5, \id
	bl t_check
	.set t_count, t_count + 1
	.endm

	.macro CHECK id, reg, val
	mr r3, \reg
	T_CMP \id, \val
	.endm

	.macro CHECK_REG id, reg, reg2
	mr r3, \reg
	mr r4, \reg2
	li r5, \id
	bl t_check
	.set t_count, t_count + 1
	.endm

	//cr field as mfcr would show it: lt=8 gt=4 eq=2 so=1
	.macro CHECK_CR id, crf, val
	li r3, 0
	bge \crf, 1f
	ori r3, r3, 8
1:	ble \crf, 2f
	ori r3, r3, 4
2:	bne \crf, 3f
	ori r3, r3, 2
3:	bns \crf, 4f
	ori r3, r3, 1
4:
	T_CMP \id, \val
	.endm

	.macro CHECK_CA id, val
	mfxer r3
	rlwinm r3, r3, 3, 31, 31
	T_CMP \id, \val
	.endm

	.macro CLR_XER
	li r0, 0
	mtxer r0
	.endm

//exceptions/interrupts (supervisor, the dol runs in supervisor)
//T_EXC_STUB vec : defines t_exc_stub_<vec> , a real mode handler that records count/srr0/srr1/tbl in
//  T_EXC_SLOT(vec) and returns w/ msr[ee] off (srr1 ee cleared) , so a level interrupt that is still
//  asserted does not re enter : the test checks the record , acks the device and turns ee back on
//  it only uses sprg0/sprg1 (r3/r4 saved there) and touches no cr , place it in .text
//T_EXC_INSTALL vec , handler : vector vec <- 'ba handler' (physical) , caches flushed , clobbers r3 r4
//T_EXC_ARM vec : T_EXC_INSTALL of the stub + its record cleared , clobbers r3 r4
//T_EE_ON / T_EE_OFF : msr[ee] , clobber r3
//T_EXC_COUNT reg , vec : reg <- times vec was taken
	.macro T_EXC_STUB vec
	.text
	.balign 4
t_exc_stub_\vec:
	mtspr 272, r3
	mtspr 273, r4
	lis r3, (T_EXC_SLOT(\vec) & 0x3FFFFFFF)@h
	ori r3, r3, (T_EXC_SLOT(\vec) & 0x3FFFFFFF)@l
	lwz r4, T_X_COUNT(r3)
	addi r4, r4, 1
	stw r4, T_X_COUNT(r3)
	mfsrr0 r4
	stw r4, T_X_SRR0(r3)
	mftb r4
	stw r4, T_X_TBL(r3)
	mfsrr1 r4
	stw r4, T_X_SRR1(r3)
	rlwinm r4, r4, 0, 17, 15
	mtsrr1 r4
	mfspr r4, 273
	mfspr r3, 272
	rfi
	.endm

	.macro T_EXC_INSTALL vec, handler
	LI32 r3, \handler
	clrlwi r3, r3, 6
	oris r3, r3, 0x4800
	ori r3, r3, 2
	LI32 r4, 0x80000000 + \vec
	stw r3, 0(r4)
	dcbst 0, r4
	sync
	icbi 0, r4
	sync
	isync
	.endm

	.macro T_EXC_ARM vec
	T_EXC_INSTALL \vec, t_exc_stub_\vec
	LI32 r4, T_EXC_SLOT(\vec)
	li r3, 0
	stw r3, T_X_COUNT(r4)
	stw r3, T_X_SRR0(r4)
	stw r3, T_X_SRR1(r4)
	stw r3, T_X_TBL(r4)
	.endm

	.macro T_EE_ON
	mfmsr r3
	ori r3, r3, T_MSR_EE
	mtmsr r3
	isync
	.endm

	.macro T_EE_OFF
	mfmsr r3
	rlwinm r3, r3, 0, 17, 15
	mtmsr r3
	isync
	.endm

	.macro T_EXC_COUNT reg, vec
	LI32 \reg, T_EXC_SLOT(\vec)
	lwz \reg, T_X_COUNT(\reg)
	.endm

#else

typedef struct
{
	unsigned int magic;
	unsigned int total;
	unsigned int passed;
	unsigned int failed;
	unsigned int first_failed;
	unsigned int pad[3];
	unsigned int log[T_LOG_MAX][3];
} t_result_block;

#endif

#endif
