#pragma once
#include "types.h"

template<u32 sz>
u32 fastcall CP_Read(u32 addr);
template<u32 sz>
void fastcall CP_Write(u32 addr,u32 data);
