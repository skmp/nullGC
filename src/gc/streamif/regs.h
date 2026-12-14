#pragma once
#include "types.h"
#include "regs.h"

template<u32 sz>
u32 StreamIf_Read(u32 addr);
template<u32 sz>
void StreamIf_Write(u32 addr,u32 data);
