#pragma once
#include "types.h"
#include "regs.h"

template<u32 sz>
u32 fastcall StreamIf_Read(u32 addr);
template<u32 sz>
void fastcall StreamIf_Write(u32 addr,u32 data);
