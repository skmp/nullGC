#pragma once
//--cpu irint : the ir interpreter as a cpu core . regions are formed , lifted , run through the profile's passes ,
//kept in a code cache keyed by (pc , mtag) and run by irint . the dispatch loop is the interpreter's (events and
//interrupts between regions , which end on guest block boundaries) . NGC_IRINT_PROFILE picks the profile (pass.h ,
//default irint) . the cache re-checks a region's guest words at every entry (irint is the oracle , not fast) , so
//code written w/o icbi still runs the new words like the interpreter from the next region entry on (a region storing
//over its own later words runs the old ones till then , the interpreter the new : jit_brls t_smc)
#include "types.h"
#include "gc/cpu_if.h"
#include "pass.h"

extern cpu_if cpu_irint;

//compiles one region at pc w/ profile p (the arena is the core's) , for tests : the region is left in *out
//(valid until the next compile) . false + err if the pipeline failed (then irint uses the interp profile)
struct nfn;
bool irint_compile(u32 pc, const jit_profile& p, u32 rflags, nfn** out, char* err, u32 errcap);
//stats
struct irint_stats
{
	u64 compiles, fails, runs, stale, flushes, invals;
};
extern irint_stats irint_st;
//the profile --cpu irint runs
void irint_set_profile(const jit_profile* p);
//the code cache for other cores (cpu_jit's fallback) : init / term it , run the region at ctx.pc (compiled w/ the
//--cpu irint profile on a miss , rfl region.h RF_*) , returns its exit kind
//counted : the last term frees it
bool irint_cache_init();
void irint_cache_term();
u32 irint_region(u32 rfl);
//drops every cached region (cpu->flush only counts : the entry check covers icbi / hid0[icfi] , a flash invalidate
//per frame or more is common in libogc code) , for code that must recompile (ctrack's blacklisted seeds)
void irint_cache_drop();
