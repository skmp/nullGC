//Cpu interface
//not much about it :p
#include "cpu_if.h"
#include "gekko/gekko_int.h"
#include "jit/cpu_irint.h"
#include "jit/cpu_jit.h"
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

cpu_if* GetIrint()
{
	return &cpu_irint;
}

cpu_if* GetJit()
{
	return &cpu_jit;
}

void cpu_code_inval(u32 pa, u32 len)
{
	if (cpu && cpu->inval)
		cpu->inval(pa, len);
}

void cpu_code_flush()
{
	if (cpu && cpu->flush)
		cpu->flush();
}
