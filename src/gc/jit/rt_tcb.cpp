//rt : tcb (rwx in .text) , stubs , dispatcher entry (rt.h) . owner : rt module
//the stubs are emitted at tcb offset 0 by the x86-64 encoder (no asm file) and survive flushes . translated code runs
//on the frame the enter stub builds , stubs call C through `mov rax , imm64 ; call rax` (any tcb placement)
#include "rt.h"
#include "gc/gc_context.h"
#include "gc/mem/gmem.h"

rt_stats rt_st;

#if NGC_JIT_HOST
#include <sys/mman.h>

//24 MB of int3 in .text (sec. 14.1 , owner decision) , page aligned , remapped rwx at init
asm(".pushsection .text.ngc_rt_tcb,\"ax\",@progbits\n"
    ".balign 4096\n"
    ".globl ngc_rt_tcb\n"
    ".hidden ngc_rt_tcb\n"
    "ngc_rt_tcb:\n"
    ".fill 25165824,1,0xCC\n"
    ".popsection\n");
extern "C" u8 ngc_rt_tcb[];
static_assert(RT_TCB_SIZE == 25165824, "the .fill above");
static_assert((RT_ALLOC & 15) == 8, "pushes + the allocation keep rsp 16 aligned");

rt_glob rt;
static u8* tcb_map;//the mmap fallback

//mov rax , fn ; call rax
static void call_c(cbuf& c, const void* fn)
{
	x_mov_ri(c, 64, X_RAX, (u64)(uintptr_t)fn);
	x_call_r(c, X_RAX);
}
//rax : go on there , 0 : back to C
static void leave(cbuf& c)
{
	x_test(c, 64, X_RAX, X_RAX);
	x_jcc(c, XC_E, (u64)(uintptr_t)rt.s_toc);
	x_jmp_r(c, X_RAX);
}
static u8* here(cbuf& c)
{
	//16 aligned entries
	while (c.len & 15)
		x_int3(c);
	return c.p + c.len;
}
//movdqu [rsp + d] , xmm n
static void st_xmm(cbuf& c, u32 n, s32 d)
{
	cb_u8(c, 0xF3);
	if (n >= 8)
		cb_u8(c, 0x44);
	cb_u8(c, 0x0F);
	cb_u8(c, 0x7F);
	cb_u8(c, 0x84 | ((n & 7) << 3));
	cb_u8(c, 0x24);
	cb_u32(c, (u32)d);
}

static void stubs_emit()
{
	cbuf c;
	cb_init(c, rt.tcb, 64 * 1024, (u64)(uintptr_t)rt.tcb);
	static const u8 csave[6] = { X_RBX, X_RBP, X_R12, X_R13, X_R14, X_R15 };
	//to C : drop the frame , callee saved regs , ret (the C caller reads rt.reason / rt.ek)
	rt.s_toc = here(c);
	x_alu_ri(c, XA_ADD, 64, X_RSP, RT_ALLOC);
	for (u32 i = 6; i-- > 0;)
		x_pop(c, csave[i]);
	x_ret(c);
	//enter(base , code) : the frame , r15 = mem_base , jmp code
	rt.s_enter = here(c);
	for (u32 i = 0; i < 6; i++)
		x_push(c, csave[i]);
	x_alu_ri(c, XA_SUB, 64, X_RSP, RT_ALLOC);
	x_mov(c, 64, X_R15, X_RDI);
	x_jmp_r(c, X_RSI);
	//exits : call stub_link ; record (the return address)
	rt.s_link = here(c);
	x_pop(c, X_RDI);
	call_c(c, (const void*)rt_c_link);
	leave(c);
	//indirect exits : ctx.pc set , edi = kind
	rt.s_disp = here(c);
	call_c(c, (const void*)rt_c_disp);
	leave(c);
	//a call record asked to leave (exception , smc) : C set pc , time , the kind
	rt.s_cont = here(c);
	call_c(c, (const void*)rt_c_cont);
	leave(c);
	//timeout tails : call stub_timeout ; record . every register into the save area first (smaps)
	rt.s_time = here(c);
	for (u32 r = 0; r < 16; r++)
		if (r != X_RSP)
			x_st(c, 64, xm_b(X_RSP, 8 + RT_SAVE_OFS + 8 * r), r);
	for (u32 r = 0; r < 16; r++)
		st_xmm(c, r, 8 + RT_SAVE_OFS + 16 * 8 + 16 * r);
	x_pop(c, X_RDI);
	x_mov(c, 64, X_RSI, X_RSP);
	call_c(c, (const void*)rt_c_time);
	leave(c);
	//entry check failed : call stub_stale ; record
	rt.s_stale = here(c);
	x_pop(c, X_RDI);
	call_c(c, (const void*)rt_c_stale);
	leave(c);
	//veneers to the call records' C side , for blocks out of rel32 reach of it (the mmap fallback) : jmp [rip+0]
	const void* vf[3] = { (const void*)rt_c_ev, (const void*)rt_c_evt, (const void*)rt_c_call };
	for (u32 i = 0; i < 3; i++)
	{
		rt.v_call[i] = here(c);
		cb_u8(c, 0xFF);
		cb_u8(c, 0x25);
		cb_u32(c, 0);
		cb_u64(c, (u64)(uintptr_t)vf[i]);
	}
	here(c);
	verify(!c.oflow);
	rt.stub_end = (c.len + 4095) & ~4095u;
}

static void* map_rw(u64 n)
{
	void* p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return p == MAP_FAILED ? 0 : p;
}


bool rt_init()
{
	if (rt.ready)
	{
		rt.refs++;
		return true;
	}
	u8* t = ngc_rt_tcb;
	rt_st.rwx_fallback = 0;
	//NGC_RT_MMAP=1 : the fallback on purpose (its test)
	const char* fm = getenv("NGC_RT_MMAP");
	if ((fm && *fm && *fm != '0') || mprotect(t, RT_TCB_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
	{
		//no rwx .text (selinux execmod , ..) : an rwx mapping , C is reached through the stubs / the veneer
		void* p = mmap(0, RT_TCB_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (p == MAP_FAILED)
		{
			ngc_log("rt: no rwx memory , translated code can't run");
			return false;
		}
		t = tcb_map = (u8*)p;
		rt_st.rwx_fallback = 1;
		ngc_log("rt: the .text remap was refused , the tcb is an rwx mmap");
	}
	rt.tcb = t;
	//the side tables , one mapping each (untouched pages cost nothing)
	rt.tab = (u32*)map_rw((u64)sizeof(u32) * (RAM_SIZE / 4));
	rt.blk = (jblock*)map_rw((u64)sizeof(jblock) * RT_MAXBLK);
	rt.rec = (rt_rec*)map_rw((u64)sizeof(rt_rec) * RT_MAXREC);
	rt.lnk = (rt_link*)map_rw((u64)sizeof(rt_link) * RT_MAXLNK);
	rt.wd = (u64*)map_rw((u64)sizeof(u64) * RT_MAXWD);
	rt.site = (u32*)map_rw((u64)sizeof(u32) * RT_MAXSITE);
	rt.sm = (u64*)map_rw((u64)sizeof(u64) * RT_MAXSM);
	if (!rt.tab || !rt.blk || !rt.rec || !rt.lnk || !rt.wd || !rt.site || !rt.sm)
	{
		ngc_log("rt: no memory for the tables");
		rt.ready = 1;
		rt.refs = 1;
		rt_term();
		return false;
	}
	stubs_emit();
	rt.used = rt.stub_end;
	rt.nblk = rt.nrec = rt.nlnk = rt.nwd = rt.nsite = rt.nsm = 0;
	rt.maxng = 1;
	rt.rfl = 0;
	rt.in_code = rt.flush_pend = rt.step = 0;
	rt.refs = 1;
	rt.ready = 1;
	rt_st.tcb_used = rt.used;
	return true;
}

void rt_term()
{
	if (!rt.ready || --rt.refs)
		return;
	if (rt_st.blocks)
		ngc_log("rt : %llu blocks , %llu KB tcb , %llu flushes , %llu links , %llu unlinks , %llu retired (%llu stale , %llu smc) , %llu runs , %llu timeouts , %llu misses , %llu calls , %llu invals , %llu icfi", (unsigned long long)rt_st.blocks, (unsigned long long)(rt_st.tcb_used >> 10), (unsigned long long)rt_st.flushes, (unsigned long long)rt_st.links, (unsigned long long)rt_st.unlinks, (unsigned long long)rt_st.retired, (unsigned long long)rt_st.stale, (unsigned long long)rt_st.smc, (unsigned long long)rt_st.runs, (unsigned long long)rt_st.timeouts, (unsigned long long)rt_st.misses, (unsigned long long)rt_st.calls, (unsigned long long)rt_st.invals, (unsigned long long)rt_st.icfi);
	gmem_code_clear();
	gmem_dirty_drain(0);
#define UNMAP(n, cnt)                                \
	if (rt.n)                                        \
		munmap(rt.n, (u64)sizeof(*rt.n) * (cnt));     \
	rt.n = 0;
	UNMAP(tab, RAM_SIZE / 4)
	UNMAP(blk, RT_MAXBLK)
	UNMAP(rec, RT_MAXREC)
	UNMAP(lnk, RT_MAXLNK)
	UNMAP(wd, RT_MAXWD)
	UNMAP(site, RT_MAXSITE)
	UNMAP(sm, RT_MAXSM)
#undef UNMAP
	if (tcb_map)
		munmap(tcb_map, RT_TCB_SIZE);
	else if (rt.tcb)
		mprotect(rt.tcb, RT_TCB_SIZE, PROT_READ | PROT_EXEC);
	tcb_map = 0;
	rt.tcb = 0;
	rt.ready = 0;
	rt.refs = 0;
}

bool rt_ready()
{
	return rt.ready != 0;
}

void rt_flush()
{
	if (!rt.ready)
		return;
	if (rt.in_code)
	{
		//from a helper inside translated code : at the next return to C
		rt.flush_pend = 1;
		return;
	}
	rt_st.flushes++;
	for (u32 i = 0; i < rt.nblk; i++)
		rt.tab[rt.blk[i].pa >> 2] = 0;
	rt.nblk = rt.nrec = rt.nlnk = rt.nwd = rt.nsite = rt.nsm = 0;
	rt.maxng = 1;
	rt.used = rt.stub_end;
	rt.flush_pend = 0;
	//no code pages , nothing pending on them
	gmem_code_clear();
	gmem_dirty_drain(0);
}

//---- dispatch ----
void rt_set_end(u64 end)
{
	gc_context* c = gc_ctx();
	s64 d = (s64)(c->snext - end);
	//clamped so exit refunds (< 256) never overflow it
	if (d > 0x3FFFFFFF)
		d = 0x3FFFFFFF;
	else if (d < -0x3FFFFFFF)
		d = -0x3FFFFFFF;
	c->dc = (s32)d;
	rt.dcref = end + (u64)d;
}

static u32 run(jblock* b, u32* ek)
{
	gc_context* c = gc_ctx();
	rt_st.runs++;
	rt_set_end(c->scyc);
	rt.reason = RT_MISS;
	rt.ek = EK_FIXED;
	rt.in_code = 1;
	((void (*)(u8*, u8*))(void*)rt.s_enter)(mem_base, b->code);
	rt.in_code = 0;
	c->scyc = rt.dcref - (u64)(s64)c->dc;
	if (rt.flush_pend)
		rt_flush();
	*ek = rt.ek;
	return rt.reason;
}

u32 rt_run(u32* ek)
{
	gc_context* c = gc_ctx();
	jblock* b = rt_lookup(c->pc, c->mtag);
	if (!b)
	{
		rt_st.misses++;
		*ek = EK_FIXED;
		return RT_MISS;
	}
	return run(b, ek);
}

u32 rt_step(u32* ek)
{
	gc_context* c = gc_ctx();
	jblock* b = rt_lookup(c->pc, c->mtag);
	if (!b)
	{
		*ek = EK_FIXED;
		return RT_MISS;
	}
	//its linked exits would chain on : unlinked (they link again under rt_run)
	for (u32 i = 0; i < b->nexit; i++)
		rt_unlink_site(rt.site[b->s0 + i]);
	rt.step = 1;
	u32 r = run(b, ek);
	rt.step = 0;
	return r;
}

#else

bool rt_init()
{
	return false;
}

void rt_term()
{
}

bool rt_ready()
{
	return false;
}

void rt_flush()
{
	rt_st.flushes++;
}

u32 rt_run(u32* ek)
{
	*ek = EK_FIXED;
	return RT_MISS;
}

u32 rt_step(u32* ek)
{
	*ek = EK_FIXED;
	return RT_MISS;
}

#endif
