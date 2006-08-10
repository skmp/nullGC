#include "gc.h"
#include "cpu_if.h"
#include "gc/bootrom/fake.h"

#include "gc/mem/mem.h"

bool gc_init()
{
	fverify(mem_init());
	verify(cpu!=0);
	fverify(cpu->init());
	
	return true;
}

void gc_reset(u32 reset_vector)
{
	mem_reset();
	cpu->reset(reset_vector);
	bootrom_fakeboot();
}

void gc_term()
{
	cpu->term();
	mem_term();
}
//emulation thread
u32 THREADCALL thread_gc_run (void* param)
{
	cpu->thread_init();
	
	cpu->run();

	cpu->thread_term();
	return 0;
}

cThread gc_thread(thread_gc_run,0);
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

//normaly will be able to detect , init , and hot swap cpu cores w/o chainging threads
void gc_set_cpu_core(u32 core)
{
	cpu=GetInterpreter();
}