#include "regs.h"

u32 gpr[32];
floatreg fpr[32];

u32 cnt;

msr_type msr;
u32 fpscr;
u32 pc;

//status bits are made onto bytes so that  setcc opcodes can be used on em :)
//their lower bit must be 1 or 0 , upper bits should allways be 0.
//i keep 8 dwords for its nibbles for speed
cr_struct cr[8];

void set_cr(u32 nv)
{
	u32 cb=0;
	for (u32 i=0;i<8;i++)
	{
		cr[i].bit0=(nv>>cb)&1;cb++;
		cr[i].bit1=(nv>>cb)&1;cb++;
		cr[i].bit2=(nv>>cb)&1;cb++;
		cr[i].bit3=(nv>>cb)&1;cb++;
	}
}
u32 get_cr()
{
	u32 rv=0;
	u32 cb=0;
	for (u32 i=0;i<8;i++)
	{
		rv|=cr[i].bit0<<cb;cb++;
		rv|=cr[i].bit1<<cb;cb++;
		rv|=cr[i].bit2<<cb;cb++;
		rv|=cr[i].bit3<<cb;cb++;
	}

	return rv;
}

//keep btyes
xer_struct xer;
void set_xer(u32 nv)
{
	xer.byte_count = nv;
}

u32 get_xer()
{
	return xer.ca;
}
