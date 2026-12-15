//the differential op fuzz (jit_fuzz.h) over every op and over straight line int / load-store sequences .
//with no lifters every insn runs through interp , so this checks the harness , region former , interp fallback
//and irint ; the module tests (jit_<module>_test.cpp) run it on their ops w/ edge values as lifters land
#include "unit.h"
#include "jit_fuzz.h"
#include "gc/gc.h"
#include "gc/jit/lift.h"

//the harness itself : a lifter for 'ori rA,rS,0' (mr) must pass , a wrong one must be caught
static bool l_mr(lctx& L)
{
	if (L.op & 0xFFFF)
		return false;
	l_wr(L, s_gpr((L.op >> 16) & 31), l_rd(L, s_gpr((L.op >> 21) & 31)));
	return true;
}
static bool l_bad(lctx& L)
{
	if (L.op & 0xFFFF)
		return false;
	l_wr(L, s_gpr((L.op >> 16) & 31), l_k32(L, 0x1234));
	return true;
}
static void tw_mr(u32 gop, u32* w, u32 it)
{
	if (gop == gisa::GOP_ori && (it & 1))
		*w &= ~0xFFFFu;
}
static u32 self_check()
{
	u32 fails = 0;
	lift_init();
	lift_fn* old = lift_table.f[gisa::GOP_ori];
	fz_cfg c;
	fz_default(c);
	c.tweak = tw_mr;
	static const u32 ops[] = { gisa::GOP_ori, gisa::GOP_addi, gisa::GOP_lwz, gisa::GOP_stw, gisa::GOP_addx, gisa::GOP_lwzu };
	lift_table.f[gisa::GOP_ori] = l_mr;
	if (fz_op(gisa::GOP_ori, c) || fz_seq(ops, 6, 16, c))
	{
		printf("jit_fuzz : the mr lifter mismatches\n");
		fails++;
	}
	lift_table.f[gisa::GOP_ori] = l_bad;
	c.verbose = 0;
	c.max_report = 0;
	if (!fz_op(gisa::GOP_ori, c) || !fz_seq(ops, 6, 16, c))
	{
		printf("jit_fuzz : a wrong lifter wasn't caught\n");
		fails++;
	}
	lift_table.f[gisa::GOP_ori] = old;
	return fails;
}

static int t_jit_fuzz()
{
	if (self_check())
		return 1;
	fz_cfg c;
	fz_default(c);
	c.iters = 40;
	c.prof[2] = &kIrintInterp;
	c.prof[3] = &kIrintFull;
	c.nprof = 4;
	u32 bad = fz_ops(0, c);
	//sequences over the integer and int load/store ops
	static u32 ops[gisa::GOP_COUNT];
	u32 n = 0;
	for (u32 g = 0; g < gisa::GOP_COUNT; g++)
	{
		const gisa::op_desc& d = gisa::desc(g);
		if (fz_safe(g) && !(d.flags & (gisa::F_FPU | gisa::F_PS | gisa::F_PRIV | gisa::F_SPR | gisa::F_BRANCH | gisa::F_TRAP)))
			ops[n++] = g;
	}
	c.iters = 100;
	for (u32 len = 2; len <= 64; len *= 2)
		bad += fz_seq(ops, n, len, c);
	printf("jit_fuzz : %u ops in sequences , %u mismatches\n", n, bad);
	gc_reset(0x80003100);
	return bad ? 1 : 0;
}
UNIT_TEST(jit_fuzz, t_jit_fuzz);
