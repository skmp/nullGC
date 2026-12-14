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
