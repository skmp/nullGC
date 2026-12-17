//fp probe kernel , position independent : runs one op over n input records
//r3 in , r4 out , r5 n , r6 fpscr before each op
//in : a0 a1 b0 b1 c0 c1 (doubles , 48 bytes) , out : d0 d1 (doubles) fpscr cr (24 bytes)
//the op (host patched at fpk_op) is op f1 , f2 (a) , f3 (b) , f4 (c) ; ps1 is set w/ ps_merge00 , so it is a single
//f1 before the op : 1.0 , 1.0
	.machine "750cl"
	.globl _start
_start:
	b 1f
	.long fpk_op - _start
1:	mfmsr r7
	ori r7, r7, 0x2000
	mtmsr r7
	isync
	stwu r1, -32(r1)
	stw r6, 12(r1)
	li r0, 0
	stw r0, 8(r1)
	lis r0, 0x3F80
	stw r0, 16(r1)
	lfs f5, 16(r1)
	lfd f0, 8(r1)
	mtctr r5
	cmpwi r5, 0
	beq 3f
2:	lfd f6, 0(r3)
	lfd f7, 8(r3)
	ps_merge00 f2, f6, f7
	lfd f6, 16(r3)
	lfd f7, 24(r3)
	ps_merge00 f3, f6, f7
	lfd f6, 32(r3)
	lfd f7, 40(r3)
	ps_merge00 f4, f6, f7
	//the merges round to single on hw , ps0 gets its whole double back (lfd keeps ps1)
	lfd f2, 0(r3)
	lfd f3, 16(r3)
	lfd f4, 32(r3)
	ps_merge00 f1, f5, f5
	li r0, 0
	mtcr r0
	mtfsf 0xFF, f0
fpk_op:
	nop
	mffs f8
	mfcr r0
	stfd f1, 0(r4)
	ps_merge11 f9, f1, f1
	stfd f9, 8(r4)
	addi r7, r4, 16
	stfiwx f8, 0, r7
	stw r0, 20(r4)
	addi r3, r3, 48
	addi r4, r4, 24
	bdnz 2b
3:	addi r1, r1, 32
	li r3, 0
	blr
