#include "vi.h"
#include "gc/cpu_if.h"

extern VArray ram;
void DrawFB(u32* ptr);

u32 vi_cycles=0;
void fastcall UpdateVI(u32 cycles)
{
	vi_cycles+=cycles;
	if (vi_cycles>(GEKKO_CLOCK/60))
	{
		vi_cycles-=(GEKKO_CLOCK/60);		
		DrawFB((u32*)&ram.data[0x00500000]);
	}
}

bool vi_init()
{
	memset(vi_regs,0,sizeof(vi_regs));
	return true;
}

void vi_reset()
{
}

void vi_term()
{
}