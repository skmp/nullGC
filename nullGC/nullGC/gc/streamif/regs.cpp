#include "regs.h"

template<u32 sz>
u32 fastcall StreamIf_Read(u32 addr)
{
	printf("Unkown Stream Interface Read from 0x%X [%d]\n",addr,sz);
	return 0;
}
template<u32 sz>
void fastcall StreamIf_Write(u32 addr,u32 data)
{
	printf("Unkown Stream Interface Write to 0x%X=0x%X [%d]\n",addr,data,sz);
}

#include "mem_funct_template_fix.h"
templ_instnc_funct(StreamIf);
