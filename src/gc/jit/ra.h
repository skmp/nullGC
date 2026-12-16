#pragma once
//ra : NRA v2 (design sec. 12) , the owner's hex-emu backward per block allocator w/ the sec. 12 fixes (Belady
//eviction , remat , spill to home , unit mask banks , state maps , validator) . owner : ra module (ra.cpp ,
//ra_valid.cpp , tests/jit_ra_test.cpp) . this header is the contract (core)
//
//input (P_HIR) : every node an H row (hreg.h hopi : operand / result classes , fixed registers , tied results ,
//clobbers incl. HF_CALL) , out of ssa : no K_VAL crosses a block (cross block values are h_ldctx / h_stctx of
//names) . f.hd is the target's description (banks , classes , alloc / callee masks , nspill)
//output (P_RA) :
//  f.hreg[id][r]  the register of each result that is used (HR_NONE : unused , and the row fixes none) ; fixed
//                 results in their register , tied ones in their operand's
//  operands       stay K_VAL (the register is the def's f.hreg) , OV_KILL on the last use of a value in the block .
//                 K_IMM / K_POOL operands get no register (the emitter picks the imm form or materializes)
//  inserted nodes h_spill (once , right after the def) , h_fill (before the nearest forward use , a new value the
//                 later uses read : chain retarget) , h_copy (fixed / tied mismatches , a value live across a
//                 clobber that can't move) , clones of HF_REMAT rows (h_const) . all flag neutral (HF_RA rows are
//                 movs) , so a flags producer / consumer pair (HF_WF .. HF_RF) select put next to each other stays
//                 intact . a value lives in one register from its def (or fill) to its last use
//  f.nspill       spill slots used , < f.hd->nspill (more : nir_fail , the region falls back)
//  f.smap[id]     state maps of sync sites (WEAK operands , hreg.h SM_*) . P2 : none (the ssa module flushes)
//  ra_st          stats (spills , fills , remats , copies , ..) , accumulated
//rules : per block , backward ; never spill a fill ; spill at the def once ; remat'd / home valid values get no slot ;
//no heap , no globals besides the stats (scratch : nir_scratch(f)) ; O(nodes) per block
//
//as built (ra.cpp has the walk) :
//  - every result that has a class gets a register (also unused ones , the row writes it) , except a remat row or an
//    h_ldctx left w/o uses (all of them reloaded) : those are dropped from the block (NF_DEAD , a dropped h_ldctx's
//    aux the node that followed it : the validator loads the slot there)
//  - a result may share a register w/ an operand that dies at the node (the row reads its operands first) , never
//    w/ a tied operand of another value , a fixed operand register or a clobber
//  - reloads : a remat clone (HF_REMAT , no value operands) , else a home refill (h_ldctx of the slot the value came
//    from , unchanged since , or of a slot it was stored to before , not written since : spill to home , no stack
//    slot) , else h_fill of its slot . nodes ra inserts carry NF_RA , and aux = the value they reload / copy (fills ,
//    home refills , copies ; a remat clone keeps its row's aux)
//  - a value that lives across a call (HF_CALL) prefers a callee saved register , one that doesn't a caller saved one
//  - WEAK operands are uses like the others (a register at the site) ; a site w/ weak operands gets a state map :
//    {slot -> SMK_REG reg} for each , the slot the value is next stored to in the block (none : nir_fail)
//  - spill slots are 8 bytes (rt.h) : a value wider than 8 bytes that has to be stored fails the region
#define NF_RA NF_NORC//H : inserted by ra (NF_NORC is G only) , aux the value (opnd) it reloads / copies
#include "pass.h"
#include "hreg.h"

struct ra_stats
{
	u64 regions, blocks, nodes;
	u64 spills, fills, remats, copies, homes;//homes : refilled from the context (unmodified loads , stored values)
	u64 drops;//remat / ldctx defs left w/o uses
	u32 maxpress[HB_MAX];//highest live units seen per bank
	u64 fails;
};
extern ra_stats ra_st;

//the pass : needs P_HIR , gives P_RA
extern const jit_pass P_ra;
//the allocator on f w/ d (the pass calls it w/ *f.hd) , false + nir_fail
bool ra_run(nfn& f, const hdesc& d);
//op may write guest context state other than through h_stctx (calls , target rows w/ side effects) : homes of guest
//slots are stale after it (synthetic names aren't) . the validator keeps its own list (ra_valid.cpp v_gwrite)
bool ra_gwrite(u32 op);
//validator (sec. 12.8) : a forward unit / spill slot simulation per block . every K_VAL operand's value is in its
//register at the use (not clobbered by a call , a fixed def or another value since) , fixed / tied constraints hold ,
//kills are last uses , every fill reads a slot its value was spilled to on the path , no cross block K_VAL , state
//maps hold their slot's value on all paths to the site . false + err (the first problem)
bool ra_validate(const nfn& f, const hdesc& d, char* err, u32 errcap);
