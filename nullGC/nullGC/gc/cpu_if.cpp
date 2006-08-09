//Cpu interface 
//not much about it :p
#include "cpu_if.h" 

extern cpu_if* cpu;

cpu_if* GetInterpreter()
{
	return 0;
}

cpu_if* GetDynarec()
{
	return GetInterpreter();
}
