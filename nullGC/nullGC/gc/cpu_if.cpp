//Cpu interface 
//not much about it :p
#include "cpu_if.h" 
#include "gekko\gekko_int.h"
#include "gekko\rec_v1\driver.h"

cpu_if* cpu;

cpu_if* GetInterpreter()
{
	return &cpu_interpreter;
}

cpu_if* GetDynarec()
{
	return &cpu_dynarec;
}
