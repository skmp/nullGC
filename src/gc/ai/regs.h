#pragma once
#include "types.h"
#include "gc/gc_context.h"

//in gc_context
#define ai_regs (gc_ctx()->ai_regs)

template<u32 sz>
u32 AI_Read(u32 addr);
template<u32 sz>
void AI_Write(u32 addr,u32 data);
