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

	log("cpu init");
	return true;
}

void int_cpu_term()
{
	log("cpu term");
}

void int_cpu_reset(u32 reset_vector)
{
	log("cpu reset");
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
	log("cpu thread init");
}

void int_cpu_thread_term()
{
	log("cpu thread term");
}

bool b_cpu_run=true;

//exeptions can be either re execution type (errors; tlb miss; more)
//or normal (external/internal interrupts)
bool fastcall check_interrupts()
{
	return false;
}
void fastcall UpdateTimers(u32 cycles)
{
	__asm
	{
		add spr[SPR_TBL*4],ecx;
		adc spr[SPR_TBU*4],0;

		sub spr[SPR_DEC*4],ecx;
		js underflow;
		ret;

underflow: //-> raise interrupt
		//mov ecx,0;
		//jmp ROFL;
		ret;
	}
}
//update system , check for interrupts
//returns true if interrupted (ie , old pc != new pc)
bool fastcall UpdateSystem(u32 cycles)
{
	UpdateTimers(cycles);
	UpdateVI(cycles);
	return check_interrupts();
}

//l33t asm c0d3 [yeshrly i need sleep]
void int_cpu_thread_run()
{
	log("cpu thread run");

	__asm
	{
		//save used registers
		//[none]

		//main cpu loop
		i_main_loop:
		{
			//inner cpu loop
			i_timeslice_loop:
			{
				//count cycles
				add cpu_cycles,CPU_BIAS;

				//get opcode
				mov ecx,pc;
				call IReadMem32;

				//save a copy of the opcode (handler param #1 ;fastcall)
				mov ecx,eax;
				//decode & execute handler
				shr eax,26;
				call cpu_opcode_opPtr[eax*4];
				
				//next opcode plz
				add pc,4;

				//continue running while timeslice < CPU_Timeslice
				cmp cpu_cycles,CPU_TIMESLICE;
				jb i_timeslice_loop;
			}

			//eax will be used later
			xor eax,eax;
			
			//fastcall ; ecx is param 1
			mov ecx,cpu_cycles;

			//zero out cpu_cycles
			mov cpu_cycles,eax;	

			//yay update !
			call UpdateSystem;	

			//still running ?
			cmp b_cpu_run,0;
			jne i_main_loop;
		}

		//restore used registers
		//[none]
	}

}


cpu_if cpu_interpreter=
{
	int_cpu_thread_init,
	int_cpu_thread_term,
	int_cpu_thread_run,
	int_cpu_init,
	int_cpu_term,
	int_cpu_reset
};