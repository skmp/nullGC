#pragma once
#include "types.h"

extern u8 vi_regs[0x1000];

template<u32 sz>
u32 fastcall VI_Read(u32 addr);
template<u32 sz>
void fastcall VI_Write(u32 addr,u32 data);
