#include "regs.h"

//status bits are made onto bytes so that  setcc opcodes can be used on em :)
//their lower bit must be 1 or 0 , upper bits should allways be 0.
//i keep 8 dwords for its nibbles for speed
void set_cr(u32 nv)
{
	for (u32 i = 0; i < 32; i++)
	{
		cr_bit(i) = (u8)(nv >> 31);
		nv <<= 1;//top bit is next bit needed
	}
}
u32 get_cr()
{
	u32 rv = 0;
	for (u32 i = 0; i < 32; i++)
	{
		rv |= cr_bit(i) << (31 - i);
	}

	return rv;
}

//keep btyes
void set_xer(u32 nv)
{
	xer.so = (nv & XER_SO) ? 1 : 0;
	xer.ov = (nv & XER_OV) ? 1 : 0;
	xer.ca = (nv & XER_CA) ? 1 : 0;
	xer.byte_count = (u8)(nv & XER_BC);
}

u32 get_xer()
{
	return (xer.so ? XER_SO : 0) | (xer.ov ? XER_OV : 0) | (xer.ca ? XER_CA : 0) | (xer.byte_count & XER_BC);
}

u32 get_cpu_mode_tag()
{
	return (HID2 & HID2_PSE) ? 1 : 0;
}