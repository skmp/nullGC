#include "gc.h"
#include "cpu_if.h"
#include "gc/bootrom/fake.h"

#include "gc/mem/mem.h"
#include "gc/cp/cp.h"
#include "gc/ai/ai.h"
#include "gc/di/di.h"
#include "gc/exi/exi.h"
#include "gc/streamif/stream_if.h"
#include "gc/si/si.h"
#include "gc/pi/pi.h"
#include "gc/pe/pe.h"
#include "gc/vi/vi.h"
#include "gc/sched.h"

//init im , in an order so everything needed is inited
//we reset em on the same order and terminate em on the oposite order
bool gc_init()
{
	fverify(mem_init());
	verify(cpu != 0);
	fverify(cpu->init());

	//here starts the fun
	fverify(cp_init());
	fverify(ai_init());
	fverify(di_init());
	fverify(exi_init());
	fverify(stream_if_init());
	fverify(si_init());
	fverify(pi_init());
	fverify(pe_init());
	fverify(vi_init());

	return true;
}

//reset in the same order as they are inited
void gc_reset(u32 reset_vector)
{
	sched_reset();
	mem_reset();
	cpu->reset(reset_vector);

	cp_reset();
	ai_reset();
	di_reset();
	exi_reset();
	stream_if_reset();
	si_reset();
	pi_reset();
	pe_reset();
	vi_reset();

	//after everything is ready , boot the bootrom (fake one here , just inits regs/mem/spr/mmr)
	bootrom_fakeboot();
}

//terminate in oposite order that they are inited
void gc_term()
{
	cp_term();
	ai_term();
	di_term();
	exi_term();
	stream_if_term();
	si_term();
	pi_term();
	pe_term();
	vi_term();

	cpu->term();
	mem_term();
}
//emulation thread
u32 THREADCALL thread_gc_run(void* param)
{
	cpu->thread_init();

	cpu->run();

	cpu->thread_term();
	return 0;
}

cThread gc_thread(thread_gc_run, 0);
void gc_start()
{
	gc_thread.Start();
}
void gc_pause()
{
	gc_thread.Suspend();
}
void gc_unpause()
{
	gc_thread.Start();
}
void gc_waitend()
{
	gc_thread.WaitToEnd(0xFFFFFFFF);
}
void gc_stop()
{
	*cpu->cpu_running = false;
}
bool gc_running()
{
	return *cpu->cpu_running;
}
void gc_reset_cpu(u32 reset_vector)
{
	cpu->reset(reset_vector);
}

extern bool int_stop_on_self_branch;
extern u64 int_max_cycles;
extern bool cpu_halt_on_invalid;
void gc_set_test_mode(bool stop_on_self_branch, u64 max_cycles)
{
	int_stop_on_self_branch = stop_on_self_branch;
	int_max_cycles = max_cycles;
	if (stop_on_self_branch)
		cpu_halt_on_invalid = true;
}
void gc_set_halt_on_invalid(bool halt)
{
	cpu_halt_on_invalid = halt;
}

//normaly will be able to detect , init , and hot swap cpu cores w/o chainging threads
void gc_set_cpu_core(u32 core)
{
	if (core == GC_CPU_INTERPRETER)
		cpu = GetInterpreter();
	else
		cpu = GetDynarec();
}