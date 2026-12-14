#pragma once
#include "types.h"
#include "gc/gc_context.h"

//in gc_context
#define pe_regs (gc_ctx()->pe_regs)

template<u32 sz>
u32 PE_Read(u32 addr);
template<u32 sz>
void PE_Write(u32 addr,u32 data);
