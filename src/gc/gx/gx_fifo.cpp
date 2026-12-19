//cp fifo consumer : the gx thread (or inline drain) , doorbell , park handshake , back pressure ,
//cp sr/pointers for the cpu , efb aperture sync
//threaded : the cpu waits for the consumer at every point it can observe it (pe/cp/pi reads , interrupt
//checks , vi fields , efb access) , the gx takes no emulated time . which commands raise or write ram is only
//known once they ran , so the waits stay (skipping one would need the cpu to parse the stream) ; they are
//made cheap instead : both sides spin a while (spin_us) before the condvars , wake ups only for a waiter
#include "gx.h"
#include "gx_cp.h"
#include "gx_fifo.h"
#include "backend.h"
#include "gc/gc_config.h"
#include "gc/gc_context.h"
#include "gc/cp/cp.h"
#include "gc/pi/pi.h"
#include "gc/pe/pe.h"
#include "platform/plat.h"
#include "prof/prf.h"

#define sh (gc_ctx()->gx)

//sh.status bits
#define GXS_BP 1//stopped at the breakpoint
#define GXS_OVF 2//dist > hiwm (--gx-watermarks)
#define GXS_UNF 4//dist < lowm (--gx-watermarks)
#define GXS_DRAW 8//a draw is half way (vertices missing)

#define FIFO_ADDR 0x03FFFFE0
#define FIFO_PTR 0x03FFFFFF
//the consumer publishes rptr/dist at least every this many bytes
#define PUBLISH_BYTES 1024
//rings smaller than this never block the producer (a command could be bigger than the room left)
#define RING_MIN_BLOCK 256
//--gx-spin auto , us : a handoff (sync , doorbell) is a few hundred ns while the other side spins , a condvar
//round trip 10-100 us (two wake ups) , gl2gears syncs ~500 times a field . covers the gaps between the
//cpu's bursts and the gx's short drains , a core idles at most this long after its last work before it sleeps
#define SPIN_US 50

//sh.cpu_waiting
#define CPUW_ROOM 1//gx_fifo_reserve : wake at every publish
#define CPUW_IDLE 2//idle_wait : wake when the consumer is idle

gx_backend* gx_be;
bool gx_be_failed;

static plat_mutex* gx_mtx;
static plat_cond* gx_cv;//consumer waits : doorbell , unpark , stop
static plat_cond* cpu_cv;//cpu waits : room , idle , parked
static plat_thread* gx_thr;
static bool gx_inline;
static bool gx_running;
static u32 spin_us;//0 : no spin (one usable host cpu)

//consumer side , gx thread (or the cpu thread inline)
static u32 rd;//read pointer , published as sh.rptr
static u32 pend;//bytes executed , not yet taken off sh.dist
static bool draw_flag;

static bool warn_ring, warn_ovf, warn_rptr;

static INLINE u32 ld(u32* p)
{
	return __atomic_load_n(p, __ATOMIC_ACQUIRE);
}
static INLINE u32 ld_sc(u32* p)
{
	return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}
static INLINE void st(u32* p, u32 v)
{
	__atomic_store_n(p, v, __ATOMIC_RELEASE);
}
static INLINE void st_sc(u32* p, u32 v)
{
	__atomic_store_n(p, v, __ATOMIC_SEQ_CST);
}

bool gx_is_inline()
{
	return gx_inline;
}

//pi cp line , breakpoint / watermarks & their cr enables , re checked like the pe one
static void cp_irq_update()
{
	u32 s = ld(&sh.status);
	for (;;)
	{
		u32 cr = sh.cr;
		bool on = ((s & GXS_BP) && (cr & CP_CR_BP_INT)) || ((s & GXS_OVF) && (cr & CP_CR_OVF_INT)) || ((s & GXS_UNF) && (cr & CP_CR_UNF_INT));
		pi_irq_set(PI_INT_CP, on);
		u32 n = ld(&sh.status);
		if (n == s)
			break;
		s = n;
	}
}

static void status_set(u32 bits, bool on)
{
	if (on)
		__atomic_fetch_or(&sh.status, bits, __ATOMIC_ACQ_REL);
	else
		__atomic_fetch_and(&sh.status, ~bits, __ATOMIC_ACQ_REL);
}

//--gx-watermarks : levels of dist against hi/lo , both sides update them when dist moves
static void wm_update(u32 d)
{
	if (!gc_cfg.gx_watermarks)
		return;
	u32 s = ld(&sh.status);
	bool ovf = d > sh.hiwm;
	bool unf = d < sh.lowm;
	if (ovf != !!(s & GXS_OVF))
		status_set(GXS_OVF, ovf);
	if (unf != !!(s & GXS_UNF))
		status_set(GXS_UNF, unf);
	if (ovf != !!(s & GXS_OVF) || unf != !!(s & GXS_UNF))
		cp_irq_update();
}

//the consumer could make progress now
static bool can_run()
{
	if (!(sh.cr & CP_CR_RD_EN) || !sh.size)
		return false;
	if (ld(&sh.status) & GXS_BP)
		return false;
	//a read pointer outside the ring : gx_drain won't read (warns)
	u32 r = ld(&sh.rptr);
	if (r < sh.base || r >= sh.base + sh.size)
		return false;
	u32 d = ld_sc(&sh.dist);
	return d != 0 && d != ld(&sh.stall);
}

static void wake_cpu()
{
	plat_mutex_lock(gx_mtx);
	plat_cond_broadcast(cpu_cv);
	plat_mutex_unlock(gx_mtx);
}

//executed bytes off dist , rptr out
static void publish()
{
	if (!pend)
		return;
	st(&sh.rptr, rd);
	u32 d = __atomic_sub_fetch(&sh.dist, pend, __ATOMIC_SEQ_CST);
	pend = 0;
	wm_update(d);
	//idle waits are woken by the consumer loop , once
	if (!gx_inline && ld_sc(&sh.cpu_waiting) == CPUW_ROOM)
		wake_cpu();
}

static void bp_hit()
{
	status_set(GXS_BP, true);
	cp_irq_update();
}

//forward distance from the read pointer to a in the ring , ~0 if a is outside
static u32 ring_to(u32 a)
{
	if (a < sh.base || a >= sh.base + sh.size)
		return ~0u;
	return a >= rd ? a - rd : a + sh.size - rd;
}

//bytes at [rd+off , rd+off+n) , in place or through the bounce buffer
static u8 bounce[GX_BOUNCE];
bool gx_src_get(gx_src* s, u32 off, u32 n, gx_stream* out)
{
	if (off + n > s->avail)
		return false;
	u32 a = s->pos + off;
	if (a >= s->top)
		a -= s->top - s->base;
	if (a + n <= s->top)
	{
		out->init_ram(a, n);
		return true;
	}
	//across the ring end : [a , top) then [base , ..) , laid out like ram
	u32 n0 = s->top - a;
	u32 n1 = n - n0;
	verify(n <= GX_BOUNCE);
#if HOST_BIG_ENDIAN
	memcpy(bounce, gptr(a, n0), n0);
	memcpy(bounce + n0, gptr(s->base, n1), n1);
#else
	memcpy(bounce + n - n0, gptr(a, n0), n0);
	memcpy(bounce, gptr(s->base, n1), n1);
#endif
	out->init_host(bounce, n);
	return true;
}

u32 gx_src_contig(gx_src* s, u32 off)
{
	u32 a = s->pos + off;
	if (a >= s->top)
		a -= s->top - s->base;
	u32 c = s->top - a;
	u32 left = s->avail - off;
	return c < left ? c : left;
}

//runs commands until there's nothing it can do , park/stop , or the breakpoint
//same code threaded and inline , true if anything ran
static bool gx_drain_run()
{
	if (!sh.size || !(sh.cr & CP_CR_RD_EN))
		return false;
	rd = ld(&sh.rptr);
	if (rd < sh.base || rd >= sh.base + sh.size)
	{
		if (!warn_rptr)
			printf("gx: cp read pointer 0x%08X outside the fifo [0x%08X , 0x%08X) , not reading\n", rd, sh.base, sh.base + sh.size);
		warn_rptr = true;
		return false;
	}
	bool any = false;
	for (;;)
	{
		if (ld(&sh.park) || ld(&sh.stop))
			break;
		if (ld(&sh.status) & GXS_BP)
			break;
		//dist >= pend , only publish takes bytes off it
		u32 avail = ld(&sh.dist) - pend;
		if (avail > sh.size)
			avail = sh.size;
		if (!avail)
			break;

		gx_src src;
		src.pos = rd;
		src.base = sh.base;
		src.top = sh.base + sh.size;
		src.avail = avail;
		src.lim = avail;
		src.dl = false;
		u32 tobp = ~0u;
		if (sh.cr & CP_CR_BP_EN)
		{
			tobp = ring_to(sh.bp);
			if (tobp == 0)
			{
				publish();
				bp_hit();
				break;
			}
			if (tobp < src.lim)
				src.lim = tobp;
		}

		u32 n = gx_cp_exec(&src);
		bool dp = gx_cp_draw_pending();
		if (dp != draw_flag)
		{
			draw_flag = dp;
			status_set(GXS_DRAW, dp);
		}
		if (!n)
		{
			//out of bytes mid command : sleep until dist moves
			publish();
			st(&sh.stall, avail);
			break;
		}
		any = true;
		if (ld(&sh.stall))
			st(&sh.stall, 0);
		rd += n;
		if (rd >= sh.base + sh.size)
			rd -= sh.size;
		pend += n;
		//a command that started before the breakpoint and ran over it
		if (tobp != ~0u && n >= tobp)
		{
			publish();
			bp_hit();
			break;
		}
		if (pend >= PUBLISH_BYTES || (!gx_inline && ld(&sh.cpu_waiting) == CPUW_ROOM))
			publish();
	}
	publish();
	return any;
}

//inline the raises are deferred like the gx thread's : the cpu sees them at the next interrupt check
//(sync'd there , ext_irq_pending) in both modes , not right after the burst
static bool gx_drain()
{
	if (!gx_inline)
		return gx_drain_run();
	bool o = pi_irq_defer(true);
	bool any = gx_drain_run();
	pi_irq_defer(o);
	return any;
}

//threaded handoffs spin (pause/yield) up to spin_us before the condvar , every 256 turns the clock is read
//and the core offered to another thread (the other side , if it shares this core w/ the spinner)
#define SPIN_WHILE(cond) \
	do \
	{ \
		if (!spin_us || !(cond)) \
			break; \
		u64 t0_ = plat_time_us(); \
		for (u32 i_ = 1; (cond); i_++) \
		{ \
			plat_cpu_relax(); \
			if (!(i_ & 255)) \
			{ \
				if (plat_time_us() - t0_ >= spin_us) \
					break; \
				plat_thread_yield(); \
			} \
		} \
	} while (0)

//gx thread
static u32 gx_thread(void* param)
{
	pi_irq_thread_async();
	plat_mutex_lock(gx_mtx);
	for (;;)
	{
		st_sc(&sh.busy, 0);
		if (ld(&sh.cpu_waiting))
			plat_cond_broadcast(cpu_cv);
		//nothing to do : spins unlocked (the cpu can sync/park) w/o announcing sleep , so the producer
		//doesn't ring , until dist moves or an unpark (atomics only , the config is read under the lock) .
		//both are read before can_run looks : a burst or a park/unpark in between ends the spin at once
		u32 d = ld_sc(&sh.dist);
		u32 k = ld_sc(&sh.kick);
		if (spin_us && !ld(&sh.stop) && (ld(&sh.park) || !can_run()))
		{
			plat_mutex_unlock(gx_mtx);
			SPIN_WHILE(ld(&sh.dist) == d && ld(&sh.kick) == k && !ld(&sh.park) && !ld(&sh.stop));
			plat_mutex_lock(gx_mtx);
		}
		//doorbell : sleeping is announced before the last look at dist , the producer looks at
		//sleeping after moving dist (both seq_cst) , so one of them sees the other
		for (;;)
		{
			if (ld(&sh.stop))
				break;
			if (!ld(&sh.park) && can_run())
				break;
			st_sc(&sh.sleeping, 1);
			if (!ld(&sh.park) && can_run())
			{
				st(&sh.sleeping, 0);
				break;
			}
			plat_cond_wait(gx_cv, gx_mtx);
			st(&sh.sleeping, 0);
		}
		if (ld(&sh.stop))
			break;
		st_sc(&sh.busy, 1);
		plat_mutex_unlock(gx_mtx);
		gx_drain();
		plat_mutex_lock(gx_mtx);
	}
	st_sc(&sh.busy, 0);
	plat_cond_broadcast(cpu_cv);
	plat_mutex_unlock(gx_mtx);
	return 0;
}

void gx_start()
{
	if (gx_running || gx_inline)
		return;
	st(&sh.stop, 0);
	spin_us = gc_cfg.gx_spin >= 0 ? (u32)gc_cfg.gx_spin : (plat_cpu_count() > 1 ? SPIN_US : 0);
	gx_thr = plat_thread_create(gx_thread, 0);
	if (!gx_thr)
	{
		printf("gx: no consumer thread , running inline\n");
		gx_inline = true;
		return;
	}
	gx_running = true;
}

void gx_stop()
{
	if (!gx_running)
		return;
	plat_mutex_lock(gx_mtx);
	st(&sh.stop, 1);
	plat_cond_signal(gx_cv);
	plat_mutex_unlock(gx_mtx);
	plat_thread_join(gx_thr);
	gx_thr = 0;
	gx_running = false;
	st(&sh.stop, 0);
}

//cpu side

void gx_fifo_reserve()
{
	if (!(sh.cr & CP_CR_LINK) || !sh.size)
		return;
	for (;;)
	{
		u32 d = ld_sc(&sh.dist);
		if (d + GP_BURST <= sh.size)
			return;
		//nothing will free room : the hw would overwrite unread commands too
		if (!(sh.cr & CP_CR_RD_EN) || (ld(&sh.status) & GXS_BP) || sh.size < RING_MIN_BLOCK || d == ld(&sh.stall) || (!gx_inline && !gx_running))
			break;
		if (gx_inline)
		{
			if (!gx_drain())
				break;
			continue;
		}
		SPIN_WHILE(ld(&sh.dist) + GP_BURST > sh.size && can_run());
		plat_mutex_lock(gx_mtx);
		st_sc(&sh.cpu_waiting, CPUW_ROOM);
		d = ld_sc(&sh.dist);
		if (d + GP_BURST > sh.size && can_run())
			plat_cond_wait(cpu_cv, gx_mtx);
		st(&sh.cpu_waiting, 0);
		plat_mutex_unlock(gx_mtx);
	}
	if (!warn_ovf)
		printf("gx: cp fifo overflow , the gather pipe overwrites unread commands (dist %u , size %u)\n", ld(&sh.dist), sh.size);
	warn_ovf = true;
}

void gx_fifo_written()
{
	if (!(sh.cr & CP_CR_LINK))
		return;
	if (!sh.size)
	{
		if (!warn_ring)
			printf("gx: linked burst w/o a usable cp fifo (base 0x%08X end 0x%08X)\n", sh.base, sh.end);
		warn_ring = true;
		return;
	}
	u32 w = sh.wptr;
	w = (w >= sh.end || w < sh.base) ? sh.base : w + GP_BURST;
	st(&sh.wptr, w);
	u32 d = __atomic_add_fetch(&sh.dist, GP_BURST, __ATOMIC_SEQ_CST);
	wm_update(d);
	if (gx_inline)
	{
		gx_drain();
		return;
	}
	if (ld_sc(&sh.sleeping))
	{
		plat_mutex_lock(gx_mtx);
		plat_cond_signal(gx_cv);
		plat_mutex_unlock(gx_mtx);
	}
}

u16 gx_cp_sr()
{
	u32 s = ld(&sh.status);
	u32 d = ld(&sh.dist);
	u16 sr = 0;
	if (s & GXS_OVF)
		sr |= CP_SR_OVF;
	if (s & GXS_UNF)
		sr |= CP_SR_UNF;
	if (s & GXS_BP)
		sr |= CP_SR_BP;
	bool rd_idle = !(sh.cr & CP_CR_RD_EN) || (s & GXS_BP) || d == 0;
	if (rd_idle)
		sr |= CP_SR_RD_IDLE;
	if (rd_idle && !(s & GXS_DRAW))
		sr |= CP_SR_CMD_IDLE;
	return sr;
}

u32 gx_cp_rptr()
{
	return ld(&sh.rptr);
}
u32 gx_cp_wptr()
{
	return ld(&sh.wptr);
}
u32 gx_cp_dist()
{
	return ld(&sh.dist);
}

//the consumer has work or is in a drain
static bool gx_active()
{
	return ld_sc(&sh.busy) || (!ld(&sh.park) && can_run());
}

//threaded : waits until the consumer did all it can , the state the cpu then sees is the one inline mode
//has after its drain at every burst . spins unlocked first (the consumer takes the lock to go idle) ,
//returns w/ the lock held
static void idle_wait()
{
	SPIN_WHILE(gx_active());
	plat_mutex_lock(gx_mtx);
	while (gx_active())
	{
		st_sc(&sh.cpu_waiting, CPUW_IDLE);
		plat_cond_wait(cpu_cv, gx_mtx);
	}
	st(&sh.cpu_waiting, 0);
}

//the lock is held from park to unpark , the consumer sleeps in between
//it runs what it can first (the change applies after everything already sent , as inline)
void gx_park()
{
	if (!gx_running)
		return;
	idle_wait();
	st(&sh.park, 1);
}

void gx_unpark()
{
	if (!gx_running)
	{
		if (gx_inline)
			gx_drain();
		return;
	}
	st(&sh.park, 0);
	//a consumer spinning since before the park didn't see it , nor the signal
	__atomic_add_fetch(&sh.kick, 1, __ATOMIC_SEQ_CST);
	plat_cond_signal(gx_cv);
	plat_mutex_unlock(gx_mtx);
}

void gx_cfg_changed(u32 ptr)
{
	cp_state* c = &gc_ctx()->cp;
	u32 bp_old = sh.bp;
	sh.base = c->fifo[CP_F_BASE] & FIFO_ADDR;
	sh.end = c->fifo[CP_F_END] & FIFO_ADDR;
	sh.size = 0;
	if (sh.end >= sh.base && sh.end + 32 <= RAM_SIZE)
		sh.size = sh.end + 32 - sh.base;
	sh.hiwm = c->fifo[CP_F_HIWM] & FIFO_PTR;
	sh.lowm = c->fifo[CP_F_LOWM] & FIFO_PTR;
	sh.bp = c->fifo[CP_F_BP] & FIFO_ADDR;
	sh.cr = c->cr;
	if (ptr == CP_F_WPTR || ptr == CP_F_RPTR)
	{
		u32 w = c->fifo[CP_F_WPTR] & FIFO_PTR;
		u32 r = c->fifo[CP_F_RPTR] & FIFO_PTR;
		if (ptr == CP_F_WPTR)
			st(&sh.wptr, w);
		else
			st(&sh.rptr, r);
		w = ld(&sh.wptr);
		r = ld(&sh.rptr);
		//the distance follows the pointers , a CP_F_DIST write after them wins
		u32 d = 0;
		if (sh.size)
			d = w >= r ? w - r : w + sh.size - r;
		st(&sh.dist, d);
	}
	else if (ptr == CP_F_DIST)
		st(&sh.dist, c->fifo[CP_F_DIST] & FIFO_PTR);
	st(&sh.stall, 0);
	warn_rptr = false;
	if (!(sh.cr & CP_CR_BP_EN) || sh.bp != bp_old)
		status_set(GXS_BP, false);
	if (gc_cfg.gx_watermarks)
		wm_update(ld(&sh.dist));
	cp_irq_update();
}

void gx_cp_clear(u16 bits)
{
	u32 b = 0;
	if (bits & CP_SR_OVF)
		b |= GXS_OVF;
	if (bits & CP_SR_UNF)
		b |= GXS_UNF;
	if (b)
	{
		status_set(b, false);
		cp_irq_update();
	}
}

//fast path : nothing to run (checked first) and not in a drain (checked after : a drain that
//was on when the first test passed is still marked busy , or done w/ all its effects)
//the draw dones done by then go to the pe (its finish latency starts here)
void gx_poll()
{
	if (gx_inline)
		gx_drain();
	else if (gx_running && (can_run() || ld_sc(&sh.busy)))
	{
		idle_wait();
		plat_mutex_unlock(gx_mtx);
	}
	pe_sync();
}

//+ the queued triangles to the backend : the efb has everything sent so far
//(threaded : under the lock w/ the consumer idle , it can't start before the unlock)
void gx_sync()
{
	if (gx_inline || !gx_running)
	{
		gx_poll();
		gx_tri_flush();
		return;
	}
	idle_wait();
	gx_tri_flush();
	plat_mutex_unlock(gx_mtx);
	pe_sync();
}

void gx_fifo_abort()
{
	gx_park();
	gx_cp_abort();
	draw_flag = false;
	status_set(GXS_DRAW, false);
	st(&sh.stall, 0);
	gx_unpark();
}

//aperture : x << 2 | y << 12 , bit 22 the z buffer , be lanes for 8/16 bit accesses
//a z word reads 0x3F800000 | z >> 1 unless PE_AR_ZRAW (measured on a wii , 32 bit reads)
u32 gx_efb_read(u32 addr, u32 sz)
{
	gx_sync();
	if (gx_prf)
		gx_prf_efb(false);
	bool z = (addr >> 22) & 1;
	u32 v = gx_be->peek((addr >> 2) & 0x3FF, (addr >> 12) & 0x3FF, z);
	if (z && !(gc_ctx()->pe.cfg[4] & PE_AR_ZRAW))
		v = 0x3F800000 | (v & 0xFFFFFF) >> 1;
	if (sz == 4)
		return v;
	if (sz == 2)
		return (u16)(v >> ((addr & 2) ? 0 : 16));
	return (u8)(v >> ((3 - (addr & 3)) * 8));
}

void gx_efb_write(u32 addr, u32 v, u32 sz)
{
	gx_sync();
	if (gx_prf)
		gx_prf_efb(true);
	u32 x = (addr >> 2) & 0x3FF, y = (addr >> 12) & 0x3FF;
	bool z = (addr >> 22) & 1;
	if (sz != 4)
	{
		u32 o = gx_be->peek(x, y, z);
		u32 sh8 = sz == 2 ? ((addr & 2) ? 0 : 16) : (3 - (addr & 3)) * 8;
		u32 m = (sz == 2 ? 0xFFFFu : 0xFFu) << sh8;
		v = (o & ~m) | ((v << sh8) & m);
	}
	gx_be->poke(x, y, z, v);
}

//block hooks
bool gx_init()
{
	gx_mtx = plat_mutex_create();
	gx_cv = plat_cond_create();
	cpu_cv = plat_cond_create();
	if (!gx_mtx || !gx_cv || !cpu_cv)
		return false;
	const char* b = gc_cfg.gx_backend;
	if (!b || strcmp(b, "sw") == 0)
		gx_be = &gx_be_sw;
	else if (strcmp(b, "null") == 0)
		gx_be = &gx_be_null;
#ifdef NGC_GX_WEBGPU
	else if (strcmp(b, "webgpu") == 0)
		gx_be = &gx_be_webgpu;
	else if (strcmp(b, "sw+webgpu") == 0)
		gx_be = &gx_be_cmp;
#else
	else if (strcmp(b, "webgpu") == 0 || strcmp(b, "sw+webgpu") == 0)
	{
		printf("gx: backend '%s' : not built (cmake -DNGC_GX_WEBGPU=ON)\n", b);
		return false;
	}
#endif
	else
	{
		printf("gx: unknown backend '%s' (sw , null , webgpu , sw+webgpu)\n", b);
		return false;
	}
	gx_be_failed = false;
	if (!gx_be->init())
		return false;
	gx_cp_init();
	//the profiler's hooks run in stream order on one thread , its texture sampler is the trace's / golden's slot , its
	//pixel / texture / bin counts come from the sw renderer
	if (gc_cfg.gx_profile && (!gc_cfg.gx_inline || gc_cfg.gx_trace || gc_cfg.gx_golden || gx_be != &gx_be_sw))
		printf("gx: --gx-profile needs --gx-inline , the sw backend and no --gx-trace / --gx-golden , not profiling\n");
	else if (gc_cfg.gx_profile)
		gx_prf_open(gc_cfg.gx_profile, gc_cfg.gx_profile_from, gc_cfg.gx_profile_to);
	return true;
}

//the consumer is stopped (gc_reset)
void gx_reset()
{
	memset(&sh, 0, sizeof(sh));
	rd = 0;
	pend = 0;
	draw_flag = false;
	warn_ring = warn_ovf = warn_rptr = false;
	gx_inline = gc_cfg.gx_inline;
	gx_cp_reset();
	gx_be->reset();
}

void gx_term()
{
	gx_stop();
	gx_prf_close();
	gx_cp_term();
	if (gx_be)
		gx_be->term();
	if (cpu_cv)
		plat_cond_destroy(cpu_cv);
	if (gx_cv)
		plat_cond_destroy(gx_cv);
	if (gx_mtx)
		plat_mutex_destroy(gx_mtx);
	cpu_cv = gx_cv = 0;
	gx_mtx = 0;
}
