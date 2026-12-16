#pragma once
//jit lockstep (design sec. 21.8) , --jit-lockstep : every guest block runs on the interpreter first (stepped , its
//ram stores logged w/ the old bytes) , is rolled back , then runs on the jit (cpu_jit_region : translated , or the
//irint fallback) from the same state ; the cpu part of the context and every byte either side stored are compared
//at the block end . the first divergence prints the block's insns , both contexts' differences , the region's IR
//and its host code , and stops the cpu (gc_jit_lockstep_failed , "jit-lockstep: diverged" for ctest)
//not checked (run once , on the jit) : blocks that touch anything but ram or the cpu context (mmio , the gather
//pipe , eciwx / ecowx , mtspr to dec / tb / unknown sprs , fetches outside ram) , counted as skipped . a jit store to
//an address the interpreter didn't store to is seen only through the context (P2 memory goes through helpers ;
//they can log once rt lands)
#include "types.h"

struct ls_stats
{
	u64 blocks, checked, skipped, diverged;
};
extern ls_stats ls_st;
//one guest block at ctx.pc in lockstep , returns the jit side's exit kind
u32 ls_block(u32 rfl);
bool ls_failed();
//stats and the failed flag cleared (tests)
void ls_reset();
