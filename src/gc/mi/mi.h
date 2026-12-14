#pragma once
#include "types.h"
#include "mi_state.h"

//mi : memory interface , 0xCC004000 , 16 bit regs
//protection regions and their interrupt are stored and read back , violations are never detected
//(no MI fault / PI_INT_MEM is ever raised , the access checks would cost every ram access)

u32 mi_read(u32 off, u32 sz);
void mi_write(u32 off, u32 v, u32 sz);

bool mi_init();
void mi_reset();
void mi_term();
