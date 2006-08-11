#pragma once
#include "types.h"

template<u32 sz>
u32 PE_Read(u32 addr);
template<u32 sz>
void PE_Write(u32 addr,u32 data);
