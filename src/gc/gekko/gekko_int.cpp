#include "gekko_int.h"
#include "regs.h"
#include "cpu_ops.h"
#include "spr.h"

#include "gc/vi/vi.h"
#include "gc/mem/mem.h"

#define exec(opname) cpu_opcode_##opname(op)

#define CPU_TIMESLICE (1000)
#define CPU_BIAS (8)

u32 cpu_cycles;

std::atomic<bool> b_cpu_run(true);

//headless test mode
bool int_stop_on_self_branch=false;
u64 int_max_cycles=0;
u64 int_total_cycles=0;

u32 RotMask[32][32];
bool int_cpu_init()
{
	for(u32 mb=0; mb<32; mb++)
	{
		for(u32 me=0; me<32; me++)
		{
			u32 mask = ( (u32) - 1 >> mb) ^ ( ( me >= 31 ) ? 0 : ( (u32) - 1 ) >> ( me + 1 ) );
			RotMask[mb][me] = ( mb > me ) ? ~( mask ) : ( mask );
		}
	}

	ngc_log("cpu init");
	return true;
}

void int_cpu_term()
{
	ngc_log("cpu term");
}

void int_cpu_reset(u32 reset_vector)
{
	ngc_log("cpu reset");
	b_cpu_run=true;
	pc=reset_vector;
	memset(gpr,0,sizeof(gpr));
	memset(fpr,0,sizeof(fpr));

	set_cr(0);
	lr=0;
	set_xer(0);
	cnt=0;
	fpscr=0;

	//stack pointer (?)
	gpr[1]=0x81600000;

	spr_reset();
}

void int_cpu_thread_init()
{
	ngc_log("cpu thread init");
}

void int_cpu_thread_term()
{
	ngc_log("cpu thread term");
}

void cpu_exception (u32 new_pc)
{
	//MSR |= MSR_RI;
	msr.RI=1;
	
	SRR0 = pc + 4;
	SRR1 = msr.full;
	
	msr.EE=0;
	pc = new_pc;
}
//exeptions can be either re execution type (errors; tlb miss; more)
//or normal (external/internal interrupts)
bool check_interrupts()
{
	return false;
}

void UpdateTimers(u32 cycles)
{
	//lame ? yes , works ? yes ;)
	u64 t=((u64)spr[SPR_TBU]<<32) | TBL;
	t+=cycles;
	TBL=(u32)t;
	spr[SPR_TBU]=(u32)(t>>32);

	if (DEC>cycles)
		DEC-=cycles;
	else
	{
		DEC-=cycles;
		//request interrupt
	}
}
//update system , check for interrupts
//returns true if interrupted (ie , old pc != new pc)
bool UpdateSystem(u32 cycles)
{
	UpdateTimers(cycles);
	UpdateVI(cycles);
	return check_interrupts();
}
void UpdateMSR()
{
}
//was l33t asm c0d3 , plain C now
void int_cpu_end_timeslice()
{
	cpu_cycles=CPU_TIMESLICE;
}

void int_cpu_thread_run()
{
	ngc_log("cpu thread run");

	//main cpu loop
	do
	{
		//inner cpu loop
		while (cpu_cycles<CPU_TIMESLICE)
		{
			//count cycles
			cpu_cycles+=CPU_BIAS;

			//get opcode
			u32 op=IReadMem32(pc);

			//b . , used by the hw-tests to end
			if (op==0x48000000 && int_stop_on_self_branch)
			{
				b_cpu_run=false;
				break;
			}

			//decode & execute handler
			cpu_op_table[gekko_decode(op)](op);

			//next opcode plz
			pc+=4;
		}

		int_total_cycles+=cpu_cycles;
		u32 cycles=cpu_cycles;
		cpu_cycles=0;

		//yay update !
		UpdateSystem(cycles);

		if (int_max_cycles && int_total_cycles>=int_max_cycles)
			b_cpu_run=false;

		//still running ?
	} while (b_cpu_run);
}


cpu_if cpu_interpreter=
{
	int_cpu_thread_init,
	int_cpu_thread_term,
	int_cpu_thread_run,
	int_cpu_init,
	int_cpu_term,
	int_cpu_reset,
	&b_cpu_run
};