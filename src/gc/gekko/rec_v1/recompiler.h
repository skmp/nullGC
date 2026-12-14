#pragma once
#include "types.h"

class BasicBlock;
typedef void (__fastcall RecOpCallFP) (u32 op,u32 pc,BasicBlock* bb);
#define BLOCKLIST_MAX_CYCLES (1000)

typedef u32 BasicBlockEP();
void fastcall UpdateMSR();