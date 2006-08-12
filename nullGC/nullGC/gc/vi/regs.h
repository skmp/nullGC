#pragma once
#include "types.h"

extern u8 vi_regs[0x1000];

#define VI_VTR_addr				0xCC002000
#define VI_DCR_addr				0xCC002002
#define VI_TFBL_addr			0xCC00201C
#define VI_BFBL_addr			0xCC002024
#define VI_DPV_addr				0xCC00202C
#define VI_DPV					reg_16(vi_regs,VI_DPV_addr & 0xFFF)
#define VI_DPH_addr				0xCC00202E
#define VI_DI0_addr				0xCC002030
#define VI_DI1_addr				0xCC002034
#define VI_DI2_addr				0xCC002038
#define VI_DI3_addr				0xCC00203C

template<u32 sz>
u32 fastcall VI_Read(u32 addr);
template<u32 sz>
void fastcall VI_Write(u32 addr,u32 data);
