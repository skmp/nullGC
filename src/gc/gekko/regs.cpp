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

//the asm code here is just to prove its possible :p
void set_cr(u32 nv)
{
#define ASM_CR
#ifdef ASM_CR
#define set_cr_bits(base) __asm shl eax,1 __asm setc cr[base*4].bit0 __asm shl eax,1 __asm setc cr[base*4].bit1	__asm shl eax,1 __asm setc cr[base*4].bit2 __asm shl eax,1 __asm setc cr[base*4].bit3
	__asm
	{
		mov eax,nv;
		set_cr_bits(0);
		set_cr_bits(1);
		set_cr_bits(2);
		set_cr_bits(3);
		set_cr_bits(4);
		set_cr_bits(5);
		set_cr_bits(6);
		set_cr_bits(7);
	}
#undef set_cr_bits
#else
	for (u32 i=0;i<32;i++)
	{
		cr_bit(i)=(u8)(nv>>31);
		nv<<=1;	//top bit is next bit needed
	}
#endif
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
xer_struct xer;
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


#define cr_bits(xx) &cr[xx].bit0,\
					&cr[xx].bit1,\
	                &cr[xx].bit2,\
	                &cr[xx].bit3
u8* cr_rev_index[32]=
{
	//bit 0-3
	cr_bits(0),
	
	//bit 4-7
	cr_bits(1),

	//bit 8-11
	cr_bits(2),

	//bit 12-15
	cr_bits(3),

	//bit 16-19
	cr_bits(4),

	//bit 20-23
	cr_bits(5),

	//bit 24-27
	cr_bits(6),

	//bit 28-31
	cr_bits(7)
};
#undef cr_bits


u32 get_cpu_mode_tag()
{
	return HID2.PSE;
}