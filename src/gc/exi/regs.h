#pragma once
#include "types.h"

template<u32 sz>
u32 EXI_Read(u32 addr);
template<u32 sz>
void EXI_Write(u32 addr,u32 data);
