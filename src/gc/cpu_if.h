#pragma once
#include "types.h"

typedef bool cpu_initFP();
typedef void cpu_termFP();
typedef void cpu_resetFP(u32 reset_vector);

typedef void cpu_thread_initFP();
typedef void cpu_thread_termFP();
typedef void cpu_thread_runFP();

struct cpu_if
{
	cpu_thread_initFP* thread_init;
	cpu_thread_termFP* thread_term;

	cpu_thread_runFP* run;
	cpu_initFP* init;
	cpu_termFP* term;
	cpu_resetFP* reset;
	std::atomic<bool>* cpu_running;
};
extern cpu_if* cpu;

cpu_if* GetInterpreter();
cpu_if* GetDynarec();

#define GEKKO_CLOCK (486*1000*1000)