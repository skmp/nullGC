#include "driver.h"
#include <windows.h>
#include <time.h>
#include <float.h>

/*
#include "dc/sh4/sh4_interpreter.h"
#include "dc/sh4/sh4_opcode_list.h"
#include "dc/sh4/sh4_registers.h"
#include "dc/sh4/sh4_if.h"
#include "dc/pvr/pvr_if.h"
#include "dc/aica/aica_if.h"
#include "dc/gdrom/gdrom_if.h"
#include "dc/sh4/intc.h"
#include "dc/sh4/tmu.h"
#include "dc/sh4/sh4_cst.h"
#include "dc/mem/sh4_mem.h"

#include "emitter/shil_compile_slow.h"

#include "analyser.h"
*/

#include "recompiler.h"
#include "blockmanager.h"
#include "ppc_analyser.h"

#include "gc/gekko/gekko_int.h"
#include "gc/gekko/regs.h"
#include "gc/gekko/cpu_ops.h"
#include "gc/gekko/spr.h"

#include "gc/vi/vi.h"
#include "gc/mem/mem.h"

#include "il/il_compiler.h"

#define CPU_TIMESLICE	(BLOCKLIST_MAX_CYCLES)
bool b_rec_cpu_run=true;

CompiledBlockInfo*  fastcall CompileBasicBlock(u32 pc)
{
	CompiledBlockInfo* cblock;
	BasicBlock* block=new BasicBlock();
	
	//scan code
	ppc_ScanCode_BB(pc,block);
	
	//Fill block lock type info
	FillLockInfo_BB(block);
	
	//analyse code [generate il/block type]
	ppc_AnalyseCode_BB(block);

	//Compile code
	ilc_Compile_BB(block);

	//register to block manager
	RegisterBlock(cblock=&block->cBB->cbi);
	delete block;
	

	//return pointer
	return cblock;
}

INLINE CompiledBlockInfo* fastcall FindOrRecompileCode(u32 pc)
{
	CompiledBlockInfo* cblock=FindBlock(pc);
	
	if (cblock)
		return cblock;
	else
		return CompileBasicBlock(pc);
}

/*
//uh uh 
volatile bool  rec_sh4_int_bCpuRun=false;


u32 sb_count=0;
u32 nb_count=0;





CompiledBlockInfo* FindOrRecompileCode(u32 pc)
{
	
	return GetRecompiledCode(pc);
}

u32 rec_cycles=0;
u32 THREADCALL rec_sh4_int_ThreadEntry(void* ptar)
{
	//just cast it
	ThreadCallbackFP* ptr=(ThreadCallbackFP*) ptar;

	ptr(true);//call the callback to init
	
	
//	pExitBlock=0;
	rec_cycles=0;
	SetFloatStatusReg();
	while(true)
	{
		CompiledBlockInfo* currBlock=GetRecompiledCode(pc);
		//rec_cycles+=currBlock->cycles;
		BasicBlockEP* fp=currBlock->Code;
		
#ifdef X86
		//call block :)
#ifndef PROFILE_DYNAREC_CALL
		//DynaPrintLinkStart();
		__asm
		{
			push esi;
			push edi
			push ebx
			push ebp
		}

		fp();


		__asm 
		{
			pop ebp
			pop ebx
			pop edi
			pop esi;
		}

		//DynaPrintLinkEnd();
#else	
		//call it using a helper function
		//so we can profile :)
		__asm
		{
			mov ecx,fp;
			call DoRunCode;
		}
#endif
#endif

		if (rec_cycles>(CPU_TIMESLICE*9/10))
		{
			UpdateSystem(rec_cycles);
#ifdef PROFILE_DYNAREC
			total_cycles+=rec_cycles;
#endif
			if (rec_sh4_int_bCpuRun==false)
				break;
			rec_cycles=0;
		}
	}
	ptr(false);//call the callback

	return 0;
}


//interface
void rec_Sh4_int_Run(ThreadCallbackFP* tcb)
{
	if (rec_sh4_int_thr_handle)
	{
		printf("recSh4_int_Run: Cpu allready running\n");
	}
	else
	{
		rec_sh4_int_bCpuRun=true;
		rec_sh4_int_thr_handle=new cThread(rec_sh4_int_ThreadEntry_stub,tcb);

		if (rec_sh4_int_thr_handle==0)
		{
			printf("recSh4_int_Run: Thread creation failed\n");
		}
		rec_sh4_int_thr_handle->Start();
	}
}

void rec_Sh4_int_Stop()
{
	if (rec_sh4_int_bCpuRun)
	{
		rec_sh4_int_bCpuRun=false;
		//wait for thread to exit
		rec_sh4_int_thr_handle->WaitToEnd((u32)-1);
		delete rec_sh4_int_thr_handle;
		rec_sh4_int_thr_handle=0;
	}
	if (rec_sh4_int_thr_handle)
	{
		delete rec_sh4_int_thr_handle;
		rec_sh4_int_thr_handle=0;
	}
}

void rec_Sh4_int_Step() 
{
	if (rec_sh4_int_bCpuRun)
	{
		printf("recSh4 Is running , can't step\n");
	}
	else
	{
		u32 op=ReadMem16(pc);
		ExecuteOpcode(op);
		pc+=2;
	}
}

void rec_Sh4_int_Skip() 
{
	if (rec_sh4_int_bCpuRun)
	{
		printf("recSh4 Is running , can't Skip\n");
	}
	else
	{
		pc+=2;
	}
}

void rec_Sh4_int_Reset(bool Manual) 
{
	if (rec_sh4_int_bCpuRun)
	{
		printf("Sh4 Is running , can't Reset\n");
	}
	else
	{
		Sh4_int_Reset(Manual);

		ResetAnalyser();
		ResetBlockManager();
		
		//Any more registers have default value ?
		printf("recSh4 Reset\n");
	}
}

void rec_Sh4_int_Init() 
{
	//InitHash();
	Sh4_int_Init();
	InitAnalyser();
	InitBlockManager();
	printf("recSh4 Init\n");
}

void rec_Sh4_int_Term() 
{
	TermBlockManager();
	TermAnalyser();
	Sh4_int_Term();
	printf("recSh4 Term\n");
}

bool rec_Sh4_int_IsCpuRunning() 
{
	return rec_sh4_int_bCpuRun;
}
*/

//update system , check for interrupts
//returns true if interrupted (ie , old pc != new pc)
bool fastcall UpdateSystem(u32 cycles);
//rest of "interpreter" functions (interpreter never got implemented :p)
bool int_cpu_init();
void int_cpu_term();
void int_cpu_reset(u32 reset_vector);
void int_cpu_thread_init();
void int_cpu_thread_term();

#define exec(opname) cpu_opcode_##opname(op)

extern u32 cpu_cycles;


bool rec_cpu_init()
{
	int_cpu_init();
	block_manager_init();
	ngc_log("cpu init");
	return true;
}

void rec_cpu_term()
{
	int_cpu_term();
	block_manager_term();
	ngc_log("cpu term");
}

void rec_cpu_reset(u32 reset_vector)
{
	block_manager_reset();
	int_cpu_reset(reset_vector);
}

void rec_cpu_thread_init()
{
	int_cpu_thread_init();
	ngc_log("cpu thread init");
}

void rec_cpu_thread_term()
{
	int_cpu_thread_term();
	ngc_log("cpu thread term");
}



//update system , check for interrupts
//returns true if interrupted (ie , old pc != new pc)
bool fastcall UpdateSystem(u32 cycles);

#pragma warning( disable : 4731) //-> dont warn about ebp edit :)
void rec_cpu_thread_run()
{
	ngc_log("cpu thread run");
	b_rec_cpu_run=true;
	do 
	{
		CompiledBlockInfo* block = FindOrRecompileCode(pc);

		BasicBlockEP* fp=block->Code;

		//we can freely use esi,edi,ebx,ebp on dynarec code :)
		__asm
		{
			push esi;
			push edi
			push ebx
			push ebp
		}

		fp();

		__asm 
		{
			pop ebp
			pop ebx
			pop edi
			pop esi;
		}
	}
	while(b_rec_cpu_run);
}
#pragma warning( default : 4731)

cpu_if cpu_dynarec=
{
	rec_cpu_thread_init,
	rec_cpu_thread_term,
	rec_cpu_thread_run,
	rec_cpu_init,
	rec_cpu_term,
	rec_cpu_reset,
	&b_rec_cpu_run
};