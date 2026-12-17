//nullGC hw-tests: gx fifo command macros (include after test.h)
//commands go through the write gather pipe (0xCC008000) into the fifo GX_FIFO_INIT set up , cp linked
//register use : r30 = the pipe (set by GX_FIFO_INIT , keep it) , r8 temp , the wait/check macros clobber
//r3-r8 , cr0 and ctr like the CHECK macros
//the gather pipe sends 32 byte bursts , the gp only sees whole ones : every emit macro counts its bytes
//(gx_fill , mod 32 at assembly time) , GX_FLUSH pads w/ nops to the next burst so all before it goes out
//code that emits a run time number of bytes (loops) must keep gx_fill right (GX_FILL_ADD) or use GX_FLUSH32
//sources : public flipper register/command descriptions (yagcd) , see each test's header
#ifndef NGC_GX_H
#define NGC_GX_H

#define GX_PIPE_ADDR	0xCC008000
#define GX_CP_REGS	0xCC000000
#define GX_PE_REGS	0xCC001000
#define GX_PI_REGS	0xCC003000
#define GX_EFB		0xC8000000	//peek/poke , x<<2 | y<<12
#define GX_EFB_Z	0xC8400000

//cp mmio (16 bit) , fifo regs lo half at +0 , hi at +2
#define GX_CP_SR	0x00
#define GX_CP_CR	0x02
#define GX_CP_CLEAR	0x04
#define GX_CP_BASE	0x20
#define GX_CP_END	0x24
#define GX_CP_HIWM	0x28
#define GX_CP_LOWM	0x2C
#define GX_CP_DIST	0x30
#define GX_CP_WPTR	0x34
#define GX_CP_RPTR	0x38
#define GX_CP_BP	0x3C
#define GX_SR_OVF	0x01
#define GX_SR_UNF	0x02
#define GX_SR_RD_IDLE	0x04
#define GX_SR_CMD_IDLE	0x08
#define GX_SR_BP	0x10
#define GX_CR_RD_EN	0x01
#define GX_CR_BP_EN	0x02
#define GX_CR_OVF_INT	0x04
#define GX_CR_UNF_INT	0x08
#define GX_CR_LINK	0x10
#define GX_CR_BP_INT	0x20

//pe mmio (16 bit)
#define GX_PE_ISR	0x0A
#define GX_PE_TOKEN	0x0E
#define GX_ISR_TOKEN_EN	1
#define GX_ISR_FINISH_EN	2
//write 1 to ack , they read 0
#define GX_ISR_TOKEN	4
#define GX_ISR_FINISH	8

//pi mmio (32 bit)
#define GX_PI_INTSR	0x00
#define GX_PI_INTMR	0x04
#define GX_PI_FIFO_BASE	0x0C
#define GX_PI_FIFO_END	0x10
#define GX_PI_FIFO_WPTR	0x14
#define GX_PI_GP_RESET	0x18
#define GX_PI_INT_PE_TOKEN	0x200
#define GX_PI_INT_PE_FINISH	0x400
#define GX_PI_INT_CP	0x800

//draw primitives (GX_DRAW prim)
#define GX_QUADS	0
#define GX_TRIS		2
#define GX_STRIP	3
#define GX_FAN		4
#define GX_LINES	5
#define GX_LINESTRIP	6
#define GX_POINTS	7

//poll loops give up after this many reads
#define GX_TIMEOUT	0x01000000

#ifdef __ASSEMBLER__

	.set gx_fill, 0

	.macro GX_FILL_ADD n
	.set gx_fill, (gx_fill + (\n)) & 31
	.endm

	//raw stream bytes
	.macro GX_U8 v
	li r8, (\v) & 0xFF
	stb r8, 0(r30)
	GX_FILL_ADD 1
	.endm

	.macro GX_U16 v
	li r8, 0
	ori r8, r8, (\v) & 0xFFFF
	sth r8, 0(r30)
	GX_FILL_ADD 2
	.endm

	.macro GX_U32 v
	LI32 r8, \v
	stw r8, 0(r30)
	GX_FILL_ADD 4
	.endm

	//a register's low byte/half/word
	.macro GX_U8R reg
	stb \reg, 0(r30)
	GX_FILL_ADD 1
	.endm

	.macro GX_U16R reg
	sth \reg, 0(r30)
	GX_FILL_ADD 2
	.endm

	.macro GX_U32R reg
	stw \reg, 0(r30)
	GX_FILL_ADD 4
	.endm

	//an ieee single (its bits from .rodata)
	.macro GX_F32 v
	.pushsection .rodata
	.balign 4
.Lgx_f\@:
	.float \v
	.popsection
	lis r8, .Lgx_f\@@ha
	lwz r8, .Lgx_f\@@l(r8)
	stw r8, 0(r30)
	GX_FILL_ADD 4
	.endm

	//commands
	.macro GX_NOP
	GX_U8 0x00
	.endm

	//bp reg <- 24 bit value
	.macro GX_BP reg, val
	GX_U8 0x61
	GX_U32 (((\reg) << 24) | ((\val) & 0xFFFFFF))
	.endm

	//bp reg <- vreg (< 1<<24)
	.macro GX_BP_R reg, vreg
	GX_U8 0x61
	oris r8, \vreg, ((\reg) << 8)
	stw r8, 0(r30)
	GX_FILL_ADD 4
	.endm

	.macro GX_CP reg, val
	GX_U8 0x08
	GX_U8 \reg
	GX_U32 \val
	.endm

	//one xf reg/word
	.macro GX_XF addr, val
	GX_U8 0x10
	GX_U32 \addr
	GX_U32 \val
	.endm

	//n (1-16) xf words from addr , GX_U32/GX_F32 x n follow
	.macro GX_XF_N addr, n
	GX_U8 0x10
	GX_U32 ((((\n) - 1) << 16) | (\addr))
	.endm

	//indexed xf load , which 0-3 (a-d , arrays 12-15) , n words of array[idx] to xf addr
	.macro GX_XF_INDX which, idx, addr, n
	GX_U8 (0x20 + (\which) * 8)
	GX_U32 (((\idx) << 16) | (((\n) - 1) << 12) | (\addr))
	.endm

	//addr physical , both 32 byte multiples
	.macro GX_CALL_DL addr, size
	GX_U8 0x40
	GX_U32 \addr
	GX_U32 \size
	.endm

	.macro GX_INVAL_VTX
	GX_U8 0x48
	.endm

	//draw header , n vertices of vat follow
	.macro GX_DRAW prim, vat, n
	GX_U8 (0x80 | ((\prim) << 3) | (\vat))
	GX_U16 \n
	.endm

	//nops to the next burst edge , everything emitted so far reaches the fifo
	.macro GX_FLUSH
	.rept (32 - gx_fill) & 31
	GX_NOP
	.endr
	.endm

	//32 zero bytes (the sdk's flush) , pushes everything out whatever gx_fill is , gx_fill unchanged
	.macro GX_FLUSH32
	li r8, 0
	.rept 8
	stw r8, 0(r30)
	.endr
	.endm

	//pe : token w/o interrupt (bp 0x47) , token + interrupt (bp 0x48) , draw done (bp 0x45) , all flushed
	.macro GX_TOKEN t
	GX_BP 0x47, \t
	GX_FLUSH
	.endm

	.macro GX_TOKEN_INT t
	GX_BP 0x48, \t
	GX_FLUSH
	.endm

	.macro GX_DRAW_DONE
	GX_BP 0x45, 2
	GX_FLUSH
	.endm

	//efb copy : source rect , destination (physical) , stride bytes , then the copy control (bp 0x52)
	.macro GX_EFB_COPY x, y, w, h, dst, stride, ctrl
	GX_BP 0x49, ((\x) & 0x3FF) | (((\y) & 0x3FF) << 10)
	GX_BP 0x4A, (((\w) - 1) & 0x3FF) | ((((\h) - 1) & 0x3FF) << 10)
	GX_BP 0x4B, ((\dst) >> 5)
	GX_BP 0x4D, ((\stride) >> 5)
	GX_BP 0x52, \ctrl
	.endm

	//cp 32 bit fifo reg (r7 = cp regs) , lo half then hi
	.macro GX_CP32 off, val
	LI32 r8, \val
	sth r8, (\off)(r7)
	srwi r8, r8, 16
	sth r8, (\off)+2(r7)
	.endm

	//pi + cp fifo at physical base , size bytes (32 multiple) , watermarks at size-16k/size/2 (or 3/4 , 1/4
	//of small ones) , cp linked + read enabled , no breakpoint ; r30 = the pipe , gx_fill = 0
	//the pipe must be empty (nothing gathered since the last flush)
	.macro GX_FIFO_INIT base, size
	LI32 r7, GX_PI_REGS
	LI32 r8, \base
	stw r8, GX_PI_FIFO_BASE(r7)
	LI32 r8, (\base) + (\size) - 4
	stw r8, GX_PI_FIFO_END(r7)
	LI32 r8, \base
	stw r8, GX_PI_FIFO_WPTR(r7)
	LI32 r7, GX_CP_REGS
	li r8, 0
	sth r8, GX_CP_CR(r7)
	GX_CP32 GX_CP_BASE, \base
	GX_CP32 GX_CP_END, (\base) + (\size) - 4
	.if (\size) > 0x8000
	GX_CP32 GX_CP_HIWM, (\size) - 0x4000
	GX_CP32 GX_CP_LOWM, (\size) / 2
	.else
	GX_CP32 GX_CP_HIWM, (\size) * 3 / 4
	GX_CP32 GX_CP_LOWM, (\size) / 4
	.endif
	GX_CP32 GX_CP_WPTR, \base
	GX_CP32 GX_CP_RPTR, \base
	GX_CP32 GX_CP_DIST, 0
	GX_CP32 GX_CP_BP, 0
	li r8, GX_CR_RD_EN | GX_CR_LINK
	sth r8, GX_CP_CR(r7)
	LI32 r30, GX_PIPE_ADDR
	.set gx_fill, 0
	.endm

	//cp cr <- val
	.macro GX_CP_CR_SET val
	LI32 r7, GX_CP_REGS
	li r8, \val
	sth r8, GX_CP_CR(r7)
	.endm

	//breakpoint at physical addr (32 aligned) , enabled w/ its interrupt (cr : read , link , bp , bp int)
	.macro GX_SET_BP addr
	LI32 r7, GX_CP_REGS
	GX_CP32 GX_CP_BP, \addr
	li r8, GX_CR_RD_EN | GX_CR_LINK | GX_CR_BP_EN | GX_CR_BP_INT
	sth r8, GX_CP_CR(r7)
	.endm

	//same , address in a register
	.macro GX_SET_BP_R reg
	LI32 r7, GX_CP_REGS
	sth \reg, GX_CP_BP(r7)
	srwi r8, \reg, 16
	sth r8, GX_CP_BP+2(r7)
	li r8, GX_CR_RD_EN | GX_CR_LINK | GX_CR_BP_EN | GX_CR_BP_INT
	sth r8, GX_CP_CR(r7)
	.endm

	//waits for a draw done , r3 = 1 if it came (0 : timeout) , acks it
	//polls the pi line w/ the pe finish enable on : the pe isr status bits always read 0 (measured on a wii) , a
	//pending one only shows there , while enabled . the enables are put back . msr[ee] off or masked in the pi
	.macro GX_WAIT_FINISH
	LI32 r5, GX_PE_REGS
	lhz r6, GX_PE_ISR(r5)
	andi. r6, r6, GX_ISR_TOKEN_EN | GX_ISR_FINISH_EN
	ori r4, r6, GX_ISR_FINISH_EN
	sth r4, GX_PE_ISR(r5)
	LI32 r7, GX_PI_REGS
	LI32 r4, GX_TIMEOUT
	mtctr r4
1:	lwz r3, GX_PI_INTSR(r7)
	andi. r3, r3, GX_PI_INT_PE_FINISH
	bne 2f
	bdnz 1b
2:	ori r6, r6, GX_ISR_FINISH
	sth r6, GX_PE_ISR(r5)
	srwi r3, r3, 10
	.endm

	//reg <- the pe lines at the pi (GX_PI_INT_PE_TOKEN | _FINISH) , clobbers r8 cr0
	.macro GX_PE_LINES reg
	LI32 r8, GX_PI_REGS
	lwz \reg, GX_PI_INTSR(r8)
	andi. \reg, \reg, GX_PI_INT_PE_TOKEN | GX_PI_INT_PE_FINISH
	.endm

	//gp reset (pi 0x18) , 50 us each way , for tests run one after the other on a console . clobbers r5-r8 cr0
	.macro GX_RESET
	LI32 r7, GX_CP_REGS
	li r8, 0
	sth r8, GX_CP_CR(r7)
	LI32 r7, GX_PI_REGS
	.irp v, 1, 0
	li r8, \v
	stw r8, GX_PI_GP_RESET(r7)
	mftb r5
3:	mftb r6
	subf r6, r5, r6
	cmplwi r6, 3050
	blt 3b
	.endr
	.endm

	//waits until the pe token reg reads t , r3 = the token read last
	.macro GX_WAIT_TOKEN t
	LI32 r5, GX_PE_REGS
	LI32 r4, GX_TIMEOUT
	mtctr r4
	li r6, 0
	ori r6, r6, (\t) & 0xFFFF
1:	lhz r3, GX_PE_TOKEN(r5)
	cmpw r3, r6
	beq 2f
	bdnz 1b
2:
	.endm

	//same , token in a register (low 16 bits)
	.macro GX_WAIT_TOKEN_R reg
	LI32 r5, GX_PE_REGS
	LI32 r4, GX_TIMEOUT
	mtctr r4
	clrlwi r6, \reg, 16
1:	lhz r3, GX_PE_TOKEN(r5)
	cmpw r3, r6
	beq 2f
	bdnz 1b
2:
	.endm

	//waits until cp sr & mask == val , r3 = sr read last
	.macro GX_WAIT_SR mask, val
	LI32 r5, GX_CP_REGS
	LI32 r4, GX_TIMEOUT
	mtctr r4
1:	lhz r3, GX_CP_SR(r5)
	andi. r4, r3, \mask
	cmpwi r4, \val
	beq 2f
	bdnz 1b
2:
	.endm

	//cp fifo drained : read + command idle
	.macro GX_WAIT_IDLE
	GX_WAIT_SR (GX_SR_RD_IDLE | GX_SR_CMD_IDLE), (GX_SR_RD_IDLE | GX_SR_CMD_IDLE)
	.endm

#endif

#endif
