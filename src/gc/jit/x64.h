#pragma once
//x64 : the x86-64 back end (design sec. 10 , 13) . owner : x64 module (x64_sel.cpp , x64_emit.cpp , x64_enc.cpp ,
//x64_enc.def , ops_x64.def , tests/jit_x64_test.cpp) . this header is the contract (core)
//
//P_x64_legal (M -> M , needs P_MIR) : nothing to rewrite on x86-64 , the rows below own the cases sec. 10.2 lists :
//  divs / divu guards (x64_divs / x64_divu branch around idiv / div : x/0 , 0x80000000/-1 give the interpreter's
//  results) , variable slw / srw / sraw (x64_slw .. : the 64 bit shift of the zero / sign extended value , the 6 bit
//  count gives 0 / the sign) , i64 constants that don't sign extend from 32 bits (h_const , no imm form)
//P_x64_sel (M -> H , needs P_MIR , gives P_HIR , kills P_MIR) : every M node becomes H rows (ops_h.def , ops_x64.def) ,
//  first match wins per op (sec. 10.3) . native rows for every integer , cr , xer , branch condition and context spr
//  op the lifters make ; x64_evcall of the eval for memory (P2 : helpers , no fastmem) , time (rdtime) , mmio /
//  gather pipe , lwarx / stwcx / dcbz / al4 / icbi , sprs outside the context , sar_ca w/ a variable count .
//  cr / flag fusion (sec. 10.4) : cmp4s / cmp4u / cmpeq / crbit / i1 select are deferred to their consumer : cbr ->
//  cmp (test vs 0) + jcc of the right condition set ; st_slot of a cr field -> setcc into the field's context bytes
//  (x64_setm , no register) ; a compare's flags are reused by the next consumer when nothing wrote them since ; a
//  register value only where a consumer needs one (cr4 : three leas , i1 : setcc) . guest cr slots : h_ldctx /
//  h_stctx carry the context word (an i32 , a byte per bit) , x64_crpack / x64_crunpk convert . carry chains :
//  add / sub / adc w/ bt for the carry in , setcc b / ae for ca ; a carry whose sum is dead keeps the sum's def used
//  (setcc's second operand) , so no tied def is ever unused . an op it can't lower : nir_fail , the region runs on
//  irint . sets nothing else (f.hd is jit_lower's)
//P_x64_peep (H , after ra , needs P_RA) : h_copy d <- a + x64_add d , b / x64_shl d , 1..3 w/ the flags unread ->
//  one lea (NF_FUSED on the copy) ; the emitter drops self copies and rows whose results ra left w/o a register
//x64_emit : layout (block 0 , the body in index order , exit blocks last as the cold part ; a branch to the next
//  block is dropped , jcc rel8 when the target is in reach by a sizing run's offsets , else rel32 ; if an rt site was
//  bigger than its bound the block is emitted again w/ long branches) and emit into b.cb , the runtime protocol
//  through the rt_x64_* site emitters (rt.h : block heads , exits , calls , interp) ; false + nir_fail if it can't .
//  NGC_JIT_DUMP=x64_emit prints the body's host code (jit_dis)
#include "jit.h"
#include "x64_regs.h"

extern const jit_pass P_x64_legal;
extern const jit_pass P_x64_sel;
extern const jit_pass P_x64_peep;
struct rt_bld;
bool x64_emit(nfn& f, rt_bld& b);

//stats , accumulated
struct x64_stats
{
	u64 sel_nodes, evcalls, fused, peep;
	u64 blocks, bytes;
};
extern x64_stats x64_st;
