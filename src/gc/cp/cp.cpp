#include "cp.h"

bool cp_init()
{
	memset(cp_regs,0,sizeof(cp_regs));
	return true;
}

void cp_reset()
{
}

void cp_term()
{
}