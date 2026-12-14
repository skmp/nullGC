#pragma once
#include "types.h"
#include "gc/gc_context.h"

//in gc_context
#define cp_regs (gc_ctx()->cp_regs)

template<u32 sz>
u32 CP_Read(u32 addr);
template<u32 sz>
void CP_Write(u32 addr,u32 data);
