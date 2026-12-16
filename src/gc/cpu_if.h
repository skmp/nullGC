#pragma once
#include "types.h"

typedef bool cpu_initFP();
typedef void cpu_termFP();
typedef void cpu_resetFP(u32 reset_vector);

typedef void cpu_thread_initFP();
typedef void cpu_thread_termFP();
typedef void cpu_thread_runFP();

//code invalidation , guest ram [pa , pa+len) may hold new code / every translation goes (cpu thread)
typedef void cpu_invalFP(u32 pa, u32 len);
typedef void cpu_flushFP();

struct cpu_if
{
	cpu_thread_initFP* thread_init;
	cpu_thread_termFP* thread_term;

	cpu_thread_runFP* run;
	cpu_initFP* init;
	cpu_termFP* term;
	cpu_resetFP* reset;
	std::atomic<bool>* cpu_running;

	//0 if the core keeps no translations (the interpreter)
	cpu_invalFP* inval;
	cpu_flushFP* flush;
};
extern cpu_if* cpu;

//invalidation sources call these : icbi (pa of the line) , mtspr hid0[icfi] (flush) .
//dma / loaders / efb copies go through gmem_dirty (gc/mem/gmem.h) , drained by the core at its dispatcher
void cpu_code_inval(u32 pa, u32 len);
void cpu_code_flush();

cpu_if* GetInterpreter();
cpu_if* GetDynarec();
cpu_if* GetIrint();
cpu_if* GetJit();

#define GEKKO_CLOCK (486*1000*1000)