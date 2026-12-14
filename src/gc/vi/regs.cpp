#include "regs.h"

u8 vi_regs[0x1000];

#pragma warning( disable : 4127)

template<u32 sz>
u32 fastcall VI_Read(u32 addr)
{
	switch (addr)
	{
	case VI_VTR_addr:
	case VI_DCR_addr:
	case VI_TFBL_addr:
	case VI_BFBL_addr:
	case VI_DPV_addr:
	case VI_DPH_addr:			
	case VI_DI0_addr:	
	case VI_DI1_addr:	
	case VI_DI2_addr:	
	case VI_DI3_addr:
		break;
	default :
		printf("Unkown VI Read from 0x%X [%d]\n",addr,sz);
		break;
	}
	
	read_from_arr_ret(vi_regs,addr&0xFFF,sz);
	return 0;
}
template<u32 sz>
void fastcall VI_Write(u32 addr,u32 data)
{
	printf("Unkown VI Write to 0x%X=0x%X [%d]\n",addr,data,sz);
	write_to_arr(vi_regs,addr&0xFFF,sz,data);
}

#include "mem_funct_template_fix.h"
templ_instnc_funct(VI);