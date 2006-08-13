#pragma once
#include "types.h"
#include "recompiler.h"
#include "BasicBlock.h"

#define FindBlock FindBlock_fast
CompiledBlockInfo* fastcall FindBlock_fast(u32 address);

void RegisterBlock(CompiledBlockInfo* block);
void UnRegisterBlock(CompiledBlockInfo* block);

void FillLockInfo_BB(BasicBlock* block);

void FreeSuspendedBlocks();


BasicBlock* FindOrAnalyse(u32 pc);

CompiledBlockInfo* FindOrRecompileCode(u32 pc);
void fastcall SuspendBlock(CompiledBlockInfo* block);

void block_manager_init();
void block_manager_reset();
void block_manager_term();