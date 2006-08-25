// nullGC.cpp : Defines the entry point for the console application.
//
#include "types.h"
#include "gc/gc.h"
#include "gc/mem/mem.h"

//Main thread for gui-debugger
u32 THREADCALL thread_main (void* param)
{
	gc_set_cpu_core(GC_CPU_DYNAREC);

	fverify(gc_init());

	gc_reset(0x80003100);

	fverify(LoadDol("optipong.dol"));//speedpong.dol//optipong.dol//fire.dol//wireee.dol//intro1.dol

	gc_start();
	gc_waitend();

	log("gc thead exited");

	gc_term();

	return 0;
}

//entry point , creates main thread :)
int __cdecl main(int argc, char** argv[])
{
	cThread thread(thread_main,0);
	thread.Start();
	thread.WaitToEnd(0xFFFFFFFF);


	return 0;
}

