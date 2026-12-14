#include "regs.h"

//status bits are made onto bytes so that  setcc opcodes can be used on em :)
//their lower bit must be 1 or 0 , upper bits should allways be 0.
//i keep 8 dwords for its nibbles for speed
void set_cr(u32 nv)
{
	for (u32 i=0;i<32;i++)
	{
		cr_bit(i)=(u8)(nv>>31);
		nv<<=1;	//top bit is next bit needed
	}
}
u32 get_cr()
{
	u32 rv=0;
	for (u32 i=0;i<32;i++)
	{
		rv|=cr_bit(i)<<(31-i);
	}

	return rv;
}

//keep btyes
void set_xer(u32 nv)
{
	xer.so			= (u8)((nv>>31) & 1);
	xer.ov			= (u8)((nv>>30) & 1);
	xer.ca			= (u8)((nv>>29) & 1);
	xer.byte_count	= (u8)((nv>>0) & 0x7F);
}

u32 get_xer()
{
	return (xer.so<<31) | (xer.ov<<30)| (xer.ca<<29) | (xer.byte_count);
}

u32 get_cpu_mode_tag()
{
	return HID2.PSE;
}