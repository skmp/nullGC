//wii monitor : entry , bats / caches , exception vectors , call + recover . see mon.c
//broadway (= gekko core) , entered from the homebrew channel's loader in an unknown translation state

#define PHYS(x) ((x) - 0x80000000)

	.macro LI32 reg, val
	lis \reg, (\val)@h
	ori \reg, \reg, (\val)@l
	.endm

	.section .init, "ax"
	.globl _start
_start:
	b 1f
	//for the host (wiimon.py update) : mem1 low as the loader left it , put back on quit
	.long low_save
1:
	//real mode , ee off
	LI32 r3, PHYS(1f)
	mtsrr0 r3
	li r3, 0x2000
	mtsrr1 r3
	rfi
1:
	//bats : mem1 cached / uncached , mem2 cached / uncached , the rest off
	li r0, 0
	isync
	.irp n, 528, 530, 532, 534, 536, 538, 540, 542
	mtspr \n, r0
	.endr
#ifndef MON_SELFTEST
	//broadway's extra bats
	.irp n, 560, 562, 564, 566, 568, 570, 572, 574
	mtspr \n, r0
	.endr
#endif
	isync
	LI32 r3, 0x80001FFF
	li r4, 2
	mtspr 529, r4
	mtspr 528, r3
	mtspr 537, r4
	mtspr 536, r3
	LI32 r3, 0xC0001FFF
	li r4, 0x2A
	mtspr 539, r4
	mtspr 538, r3
	LI32 r3, 0x90001FFF
	LI32 r4, 0x10000002
	mtspr 533, r4
	mtspr 532, r3
	mtspr 541, r4
	mtspr 540, r3
	LI32 r3, 0xD0001FFF
	LI32 r4, 0x1000002A
	mtspr 543, r4
	mtspr 542, r3
	isync
	//l1 caches on (invalidated) when the loader left them off
	mfspr r3, 1008
	andi. r4, r3, 0x4000
	bne 2f
	ori r4, r3, 0x4400
	mtspr 1008, r4
	ori r3, r3, 0x4000
	mtspr 1008, r3
	sync
2:	andi. r4, r3, 0x8000
	bne 3f
	ori r4, r3, 0x8800
	isync
	mtspr 1008, r4
	ori r3, r3, 0x8000
	mtspr 1008, r3
	isync
3:
	//translation on , clear bss , stack
	LI32 r3, 4f
	mtsrr0 r3
	li r3, 0x3032
	mtsrr1 r3
	rfi
4:	LI32 r3, __bss_start
	LI32 r4, __bss_end
5:	cmplw r3, r4
	bge 6f
	stw r0, 0(r3)
	addi r3, r3, 4
	b 5b
6:	LI32 r1, _stack_top
	stwu r0, -16(r1)
	bl mon_main
	//quit : the loader's stub (mem1 low is back)
	LI32 r3, 0x80001800
	mtlr r3
	blr

	.text
//sprs a probe may leave changed
	.globl mon_cpu_reset
mon_cpu_reset:
	LI32 r3, 0xE0000000
	mtspr 920, r3
	LI32 r3, 0x0C008000
	mtspr 921, r3
	li r3, 0
	.irp n, 912, 913, 914, 915, 916, 917, 918, 919
	mtspr \n, r3
	.endr
	isync
	blr

//u32 mon_call(u32* regs , u32 msr , u32 dec) : regs[0] = addr , [1..4] = r3-r6 , result in mon_exc
//status 0 (returned , r3) or the vector that ended it
	.globl mon_call
mon_call:
	mflr r0
	stw r0, 4(r1)
	stwu r1, -256(r1)
	stmw r13, 16(r1)
	mfcr r0
	stw r0, 12(r1)
	lis r7, mon_sp@ha
	stw r1, mon_sp@l(r7)
	mr r8, r3
	mtdec r5
	lwz r0, 0(r8)
	mtctr r0
	lwz r3, 4(r8)
	lwz r6, 16(r8)
	lwz r9, 8(r8)
	lwz r5, 12(r8)
	mtmsr r4
	isync
	mr r4, r9
	bctrl
	//a normal return , also where the rebuilt hw-tests jump (t_finish)
	.globl mon_ret
mon_ret:
	lis r7, mon_exc@ha
	addi r7, r7, mon_exc@l
	stw r3, 4(r7)
	li r3, 0
	stw r3, 0(r7)
mon_recover:
	li r3, 0x3032
	mtmsr r3
	isync
	lis r7, mon_sp@ha
	lwz r1, mon_sp@l(r7)
	cmpwi r1, 0
	bne 1f
	//not in a call : the monitor itself
	LI32 r1, _stack_top - 64
	b mon_crash
1:	lwz r0, 12(r1)
	mtcr r0
	li r0, 0
	stw r0, mon_sp@l(r7)
	lmw r13, 16(r1)
	addi r1, r1, 256
	lwz r0, 4(r1)
	mtlr r0
	lis r3, mon_exc@ha
	lwz r3, mon_exc@l(r3)
	blr

//every vector : li r4 , vec ; b here (real mode)
	.globl mon_handler
mon_handler:
	LI32 r3, PHYS(mon_exc)
	stw r4, 0(r3)
	mfsrr0 r4
	stw r4, 8(r3)
	mfsrr1 r4
	stw r4, 12(r3)
	mfdar r4
	stw r4, 16(r3)
	mfdsisr r4
	stw r4, 20(r3)
	mflr r4
	stw r4, 24(r3)
	stw r1, 28(r3)
	LI32 r4, mon_recover
	mtsrr0 r4
	li r4, 0x3032
	mtsrr1 r4
	rfi

	.bss
	.balign 32
	.globl mon_exc
mon_exc:
	.space 32
mon_sp:
	.space 4
