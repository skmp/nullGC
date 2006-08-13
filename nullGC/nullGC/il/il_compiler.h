#pragma once
#include "types.h"
#include "gc/gekko/rec_v1/basicblock.h"

void* fastcall bb_link_compile_inject_F_stub();
void* fastcall bb_link_compile_inject_T_stub();
void  ilc_BlockSuspended(CompiledBlockInfo* block);
CompiledBlockInfo* ilc_Compile_BB(BasicBlock* block);