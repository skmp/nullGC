//Cpu interface 
//not much about it :p
#include "cpu_if.h" 
#include "gekko/gekko_int.h"
#ifdef NGC_DYNAREC
#include "gekko/rec_v1/driver.h"
#endif

cpu_if* cpu;

cpu_if* GetInterpreter()
{
	return &cpu_interpreter;
}

cpu_if* GetDynarec()
{
#ifdef NGC_DYNAREC
	return &cpu_dynarec;
#else
	EMUWARN("built w/o NGC_DYNAREC, using the interpreter");
	return &cpu_interpreter;
#endif
}
