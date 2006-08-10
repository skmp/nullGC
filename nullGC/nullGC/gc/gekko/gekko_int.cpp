#include "gekko_int.h"
#include "regs.h"
#include "cpu_ops.h"
#include "spr.h"

#include "gc\mem\mem.h"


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
#define exec(opname) cpu_opcode_##opname(op)

void int_cpu_thread_run()
{
	log("cpu thread run");

	u32 opcnt=0;
	while(b_cpu_run)
	{
		u32 op=ReadMem32(pc);
		//execute the opcode
		cpu_opcode_opPtr[op>>26](op);
		//next opcode kthx
		pc+=4;
		opcnt++;
		if (opcnt > 500000)
		{
			opcnt=0;
			void DrawFB(u32* ptr);
			extern VArray ram;
			DrawFB((u32*)&ram.data[0x00500000]);
		}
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
