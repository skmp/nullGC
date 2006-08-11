#include "pe.h"

bool pe_init()
{
	memset(pe_regs,0,sizeof(pe_regs));
	return true;
}

void pe_reset()
{
}

void pe_term()
{
}