#pragma once
#include "types.h"
#include "gc/gc_context.h"

//in gc_context
#define pi_regs (gc_ctx()->pi_regs)

template<u32 sz>
u32 PI_Read(u32 addr);
template<u32 sz>
void PI_Write(u32 addr,u32 data);
