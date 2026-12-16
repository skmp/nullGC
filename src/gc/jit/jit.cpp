//the jit's compile driver (jit.h) , core
#include "jit.h"
#include "passes.h"
#include "region.h"
#include "ra.h"
#include "x64.h"
#include "rt.h"
#include "platform/plat.h"

static_assert(RT_NSPILL == kX64.nspill, "the frame has the spill slots ra hands out");

jit_stats jit_st;

static const jit_pass* const pipe_x64[] = { &P_gdead, &P_lift, &P_ctrack, &P_dce, &P_ossa, &P_x64_legal, &P_x64_sel, &P_ra, &P_x64_peep };
const jit_profile kJitX64Prof = { "jit", GISA_BLK_CAP, 1, false, false, false, false, 0, pipe_x64, (u8)(sizeof(pipe_x64) / sizeof(pipe_x64[0])) };
const jit_target kJitX64 = { "x64", &kX64, &kJitX64Prof, x64_emit };

const jit_target& jit_host()
{
	return kJitX64;
}

static nir_arena* ar;
static nfn F;

bool jit_init()
{
	if (!ar)
		ar = nir_arena_new();
	return ar != 0;
}

void jit_term()
{
	nir_arena_free(ar);
	ar = 0;
}

bool jit_lower(const jit_target& t, u32 pc, u32 rfl, nfn** out, char* err, u32 errcap)
{
	jit_init();
	u64 t0 = plat_time_us();
	F.ar = ar;
	rgn_form(F, pc, *t.prof, rfl);
	F.hd = t.hd;
	*out = &F;
	jit_st.compiles++;
	bool ok = !F.oflow;
	if (!ok)
		snprintf(err, errcap, "region former: arena overflow");
	else
		ok = pm_run(F, *t.prof, err, errcap);
	jit_st.us_lower += plat_time_us() - t0;
	if (!ok)
		jit_st.fails++;
	return ok;
}

jblock* jit_compile(const jit_target& t, u32 pc, u32 rfl, char* err, u32 errcap)
{
	nfn* f;
	if (!jit_lower(t, pc, rfl, &f, err, errcap))
		return 0;
	u64 t0 = plat_time_us();
	static rt_bld b;
	jblock* jb = 0;
	if (!rt_ready())
		snprintf(err, errcap, "rt: not ready");
	else if (!rt_begin(b, *f, rfl))
		snprintf(err, errcap, "rt: no room in the tcb");
	else if (!t.emit(*f, b))
	{
		snprintf(err, errcap, "emit: %s", f->fail ? nir_fail_msg(*f) : "failed");
		rt_abort(b);
	}
	else if (!(jb = rt_end(b)))
		snprintf(err, errcap, "rt: the block didn't fit or a site failed");
	jit_st.us_emit += plat_time_us() - t0;
	if (!jb)
	{
		jit_st.fails++;
		return 0;
	}
	jit_st.emitted++;
	jit_st.ginsns += f->ng;
	jit_st.hbytes += jb->len;
	return jb;
}

//---- time ----
u32 jit_blen(const nfn& f, u32 gi)
{
	if (gi >= f.ng)
		return 0;
	u32 g0 = gi - f.g[gi].ofs;
	u32 n = 1;
	while (g0 + n < f.ng && f.g[g0 + n].ofs == f.g[g0].ofs + n)
		n++;
	return n;
}

u32 jit_rem_at(const nfn& f, u32 id)
{
	u32 gi = f.gidx[id];
	if (gi == NIR_NOGI)
		return 0;
	return jit_blen(f, gi) - f.g[gi].ofs;
}

u32 jit_rem_after(const nfn& f, u32 id)
{
	u32 r = jit_rem_at(f, id);
	return r ? r - 1 : 0;
}
