#include "spr.h"

void spr_reset()
{
	memset(spr,0,sizeof(spr));

	lr = 0x80000100;

	DEC = 0xFFF00000;
}