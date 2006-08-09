#include "gekko_int.h"
#include "regs.h"
#include "gc\mem\mem.h"


bool int_cpu_init()
{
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

	cr=0;
	lr=0;
	xer=0;
	cnt=0;
	fpscr=0;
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

void int_cpu_thread_run()
{
	log("cpu thread run");

	while(b_cpu_run)
	{
		u32 opcode=ReadMem32(pc);
		//execute the opcode
		pc+=4;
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
