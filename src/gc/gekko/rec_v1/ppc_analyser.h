#pragma once
#include "types.h"
#include "basicblock.h"

void ppc_ScanCode_BB(u32 pc , BasicBlock* block);
void ppc_AnalyseCode_BB(BasicBlock* block);