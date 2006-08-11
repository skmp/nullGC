#include "regs.h"

template<u32 sz>
u32 fastcall AI_Read(u32 addr)
{
	printf("Unkown AI Read from 0x%X [%d]\n",addr,sz);
	return 0;
}
template<u32 sz>
void fastcall AI_Write(u32 addr,u32 data)
{
	printf("Unkown AI Write to 0x%X=0x%X [%d]\n",addr,data,sz);
}


#include "mem_funct_template_fix.h"
templ_instnc_funct(AI);