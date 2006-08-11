#include "pi.h"

bool pi_init()
{
	memset(pi_regs,0,sizeof(pi_regs));
	return true;
}

void pi_reset()
{
}

void pi_term()
{
}