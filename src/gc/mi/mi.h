#pragma once
#include "types.h"
#include "mi_state.h"

//mi : memory interface , 0xCC004000 , 16 bit regs
//protection regions and their interrupt are stored and read back , violations are never detected
//(no MI fault / PI_INT_MEM is ever raised , the access checks would cost every ram access)
//0x28 holds the memory size config (bits 0-2) , what the ipl leaves on a retail unit : 24 mb (MI_MEM_24MB) ,
//stored only (the ram size doesn't follow it) . undocumented , the encoding is the one homebrew reads
//(swiss : 0 16 mb , 1/4 32 mb , 2/6 24 mb , 3/7 48 mb , 5 64 mb)

#define MI_MEM_CFG 0x28
#define MI_MEM_24MB 2

u32 mi_read(u32 off, u32 sz);
void mi_write(u32 off, u32 v, u32 sz);

bool mi_init();
void mi_reset();
void mi_term();
