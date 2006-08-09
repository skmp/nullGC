// nullGC.cpp : Defines the entry point for the console application.
//
#include "types.h"
#include "gc\mem\mem.h"

bool gc_init()
{
	fverify(mem_init());
	return true;
}

void gc_reset()
{
	mem_reset();
}

void gc_term()
{
	mem_term();
}
//emulation thread
u32 THREADCALL thread_gc_run (void* param)
{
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


void load_dol(char*dol)
{
}

//Main thread for gui-debugger
u32 THREADCALL thread_main (void* param)
{
	fverify(gc_init());
	gc_reset();

	fverify(LoadDol("optipong.dol"));

	gc_start();
	gc_waitend();

	printf("gc thead ended ;)\n");

	gc_term();
}

int main(int argc, char** argv[])
{

	cThread thread(thread_main,0);
	thread.Start();
	thread.WaitToEnd(0xFFFFFFFF);


	return 0;
}

