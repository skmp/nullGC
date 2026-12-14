#pragma once
#include "types.h"

extern u8 ai_regs[0x1000];

template<u32 sz>
u32 AI_Read(u32 addr);
template<u32 sz>
void AI_Write(u32 addr,u32 data);
