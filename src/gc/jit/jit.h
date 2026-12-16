#pragma once
//the jit (design sec. 2 , 10 , 12-14 , 17) , core : the host gate , targets , the compile driver , time helpers for
//the emitters , the disassembly hook . the pipeline :
//
//  rgn_form -> gdead -> lift (+ braun ssa) -> ctrack -> dce -> ossa      (P1 , src/gc/jit/README.md)
//           -> x64_legal -> x64_sel  (M -> H , x64.h)  -> ra (ra.h) -> x64_peep -> x64_emit (rt_bld , rt.h) -> TCB
//
//every stage but emit is a pass of the target's profile (pass.h) , so NGC_JIT_VALIDATE / NGC_JIT_DUMP work across
//all of them . a pass that can't handle a region calls nir_fail ; the region then runs through irint (cpu_jit.h)
//modules : ra (ra.h , ra_*.cpp) , x64 (x64.h , x64_enc.h , x64_*.cpp , ops_x64.def) , rt (rt.h , rt_*.cpp)
#include "pass.h"
#include "hreg.h"

//translated code runs on x86-64 hosts (P2) . the code generator builds and its tests run everywhere : ra , select ,
//the encoders , the validators are host independent ; only rt executes code (and is a stub elsewhere)
#if defined(__x86_64__) && !defined(_WIN32)
#define NGC_JIT_X64 1
#else
#define NGC_JIT_X64 0
#endif
#define NGC_JIT_HOST NGC_JIT_X64

struct rt_bld;
struct jblock;
struct jit_target
{
	const char* name;
	const hdesc* hd;
	const jit_profile* prof;//front , mid , out of ssa , legalize , select , ra , peephole (the passes)
	//layout + emit f (P_HIR | P_RA) into the runtime's buffer (rt_begin'd) , false + nir_fail if it can't
	bool (*emit)(nfn& f, rt_bld& b);
};
extern const jit_target kJitX64;
//jit : light regions (one guest block , like irint) , the P2 pipeline
extern const jit_profile kJitX64Prof;

//---- compile ----
struct jit_stats
{
	u64 compiles, fails, emitted;//regions tried , failed (cpu_jit counts why) , in the tcb
	u64 ginsns, hbytes;//guest insns , host bytes of the emitted ones
	u64 us_lower, us_emit;//time in the pipeline / emit
};
extern jit_stats jit_st;
//the arena (one per core) , once
bool jit_init();
void jit_term();
//forms the region at pc w/ t's profile and runs the pipeline up to emit . *out (the core's arena) stays valid until
//the next compile . false + err if a pass failed (nir_fail) , validation failed or the arena overflowed
bool jit_lower(const jit_target& t, u32 pc, u32 rfl, nfn** out, char* err, u32 errcap);
//jit_lower + emit into the runtime , the published block , or 0 + err
jblock* jit_compile(const jit_target& t, u32 pc, u32 rfl, char* err, u32 errcap);
//the target cpu_jit uses (kJitX64)
const jit_target& jit_host();

//---- time (sec. 17) , for the emitters (irint does the same , irint.cpp) ----
//every guest block is charged at its head (h_gblk) ; a node of insn k (ofs in its block) sees :
//  rem_at    = len - k     charged , not run when the insn starts (its own included) : a call's record ,
//                          sched_cyc = sched_next - dc - rem_at
//  rem_after = len - k - 1 charged , not run once it is done : the refund of an exit / branch / exception after it
//nodes w/o an insn (NIR_NOGI) : 0 . len is jit_blen of the insn's guest block
u32 jit_blen(const nfn& f, u32 gi);
u32 jit_rem_at(const nfn& f, u32 id);
u32 jit_rem_after(const nfn& f, u32 id);

//---- disassembly (lockstep reports , NGC_JIT_DUMP=host) ----
//[p , p+len) at address addr as text into buf (llvm-mc or objdump if the host has them , else a hex dump) , buf
const char* jit_dis(const u8* p, u32 len, u64 addr, char* buf, u32 cap);
