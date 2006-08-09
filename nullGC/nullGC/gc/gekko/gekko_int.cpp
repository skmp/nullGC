#include "gekko_int.h"


bool int_cpu_init()
{
	return true;
}

void int_cpu_term()
{
}

void int_cpu_reset()
{
}

void int_cpu_thread_init()
{
}

void int_cpu_thread_term()
{
}

void int_cpu_thread_run()
{
}


cpu_if cpu_interpreter=
{
	int_cpu_thread_init,
	int_cpu_thread_term,
	int_cpu_thread_run,
	int_cpu_init,
	int_cpu_term,
	int_cpu_reset
};
