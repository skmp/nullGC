#include "regs.h"

u8 ai_regs[0x1000];

#pragma warning( disable : 4127)


template<u32 sz>
u32 fastcall AI_Read(u32 addr)
{
	printf("Unkown AI Read from 0x%X [%d]\n",addr,sz);
	read_from_arr_ret(ai_regs,addr&0xFFF,sz);
	return 0;
}
template<u32 sz>
void fastcall AI_Write(u32 addr,u32 data)
{
	printf("Unkown AI Write to 0x%X=0x%X [%d]\n",addr,data,sz);
	write_to_arr(ai_regs,addr&0xFFF,sz,data);
}


#include "mem_funct_template_fix.h"
templ_instnc_funct(AI);