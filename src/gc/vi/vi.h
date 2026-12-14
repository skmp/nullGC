#pragma once 
#include "types.h"
#include "regs.h"

//this time i tried -realy- hard to keep the naming done on the same way all over ..
//but i just love UpdateSystem more :p
void fastcall UpdateVI(u32 cycles);

bool vi_init();
void vi_reset();
void vi_term();