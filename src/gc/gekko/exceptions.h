#pragma once
#include "types.h"
#include "regs.h"

//exception vectors (offsets , msr[ip] adds 0xFFF00000)
#define EXC_RESET 0x100
#define EXC_MCHECK 0x200
#define EXC_DSI 0x300
#define EXC_ISI 0x400
#define EXC_EXT 0x500
#define EXC_ALIGN 0x600
#define EXC_PROGRAM 0x700
#define EXC_FPU 0x800
#define EXC_DEC 0x900
#define EXC_SC 0xC00
#define EXC_TRACE 0xD00
#define EXC_PERF 0xF00

//pending async exceptions (gc_context.exc_pending)
#define EXC_PEND_DEC 1

//take an exception now : srr0 = srr0_v , srr1 = msr bits | srr1_bits , msr per the 750cl , npc = vector
//from an opcode handler (sync) the handler must return right after , nothing else may change
//sets ctx.exc_taken (the guest block ends after the op) and updates the mode tag
void raise_exception(u32 vector, u32 srr0_v, u32 srr1_bits);

//sync helpers , srr0 = the faulting instruction (pc) unless noted
static INLINE void exc_program(u32 reason)
{
	raise_exception(EXC_PROGRAM, pc, reason);
}
//srr0 = the instruction after sc
static INLINE void exc_sc()
{
	raise_exception(EXC_SC, pc + 4, 0);
}
static INLINE void exc_alignment(u32 ea, u32 dsisr)
{
	DAR = ea;
	DSISR = dsisr;
	raise_exception(EXC_ALIGN, pc, 0);
}
static INLINE void exc_dsi(u32 ea, u32 dsisr)
{
	DAR = ea;
	DSISR = dsisr;
	raise_exception(EXC_DSI, pc, 0);
}
//fp/ps handlers start with : if (fp_check()) return;
//msr[fp]=0 -> fp unavailable (the os lazily switches fp context on it)
static INLINE bool fp_check()
{
	if (msr & MSR_FP)
		return false;
	raise_exception(EXC_FPU, pc, 0);
	return true;
}
//privileged op in user mode , handlers start with : if (priv_check()) return;
static INLINE bool priv_check()
{
	if (!(msr & MSR_PR))
		return false;
	exc_program(SRR1_PROG_PRIV);
	return true;
}

//async
void exc_pend(u32 bits);
void exc_unpend(u32 bits);
//external interrupt line , pi (intsr & intmr) , level , not latched
//it is polled only between run slices , pi calls ext_irq_changed() when it raises the line
u32 ext_irq_pending();
//the external line may have gone up , if msr[ee] the loop stops and polls it now
void ext_irq_changed();
//takes the highest priority pending async exception if msr[ee] , true if one was taken
//called between instructions (pc is the next one) by the cpu loop
bool check_interrupts();

//msr writes that may enable ee (mtmsr , rfi) , make the loop re check
void msr_write(u32 v);
//rfi : msr <- srr1 (saved bits) , npc <- srr0
void exc_rfi();

//invalid/unimplemented opcode : program exception , or log + stop when cpu_halt_on_invalid
extern bool cpu_halt_on_invalid;
//set once cpu_halt_on_invalid stopped the cpu
extern bool cpu_halted_invalid;
void cpu_invalid_op(const char* name, u32 op);
