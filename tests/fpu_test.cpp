//fp / ps arithmetic : the handlers (common cases on the host fpu) against the integer fpu they fall back to , random
//ops on corner heavy operands . fpu_hw.cpp itself is checked by the hw-tests fp_vec / fp_mem (captures)
#include "unit.h"
#include "gc/gc.h"
#include "gc/gekko/cpu_ops_ps.h"
#include "gc/gekko/fpu_hw.h"
#include "gc/gekko/gisa.h"
#include "jit_fuzz.h"
#include <cfenv>

static u64 r64()
{
	u64 h = fz_rnd();
	return h << 32 | fz_rnd();
}
static u64 operand()
{
	u64 s = (u64)(fz_rnd() & 1) << 63, f = r64() >> 12;
	u32 k = fz_rnd() % 16;
	if (fz_rnd() & 1)
		f &= ~FPU_S_LOW;//a single
	else if (!(fz_rnd() & 3))
		f = (f & ~FPU_S_LOW) | 0x10000000;//halfway
	if (!(fz_rnd() & 7))
		f &= ~0ull << (fz_rnd() % 52);
	if (k == 0)
		return s;
	if (k == 1)
		return s | 0x7FF0000000000000ull | ((fz_rnd() & 1) ? f : 0);
	if (k == 2)
		return s | (u64)(fz_rnd() & 0x7FF) << 52 | f;
	if (k == 3)
		return s | (u64)(870 + fz_rnd() % 34) << 52 | f;//around a single's denormals
	if (k == 4)
		return s | (u64)(1146 + fz_rnd() % 8) << 52 | f;//and its largest
	return s | (u64)(1008 + fz_rnd() % 30) << 52 | f;
}

//regs 1-4 , marks only count where the lane is below 2^-126
struct fstate
{
	u64 v[4][2];
	u32 m[2];
	u32 fs, crf;
};
static fstate save(bool all)
{
	fstate s;
	for (u32 i = 0; i < 4; i++)
	{
		s.v[i][0] = ps0_raw(i + 1), s.v[i][1] = ps1_raw(i + 1);
		for (u32 l = 0; l < 2; l++)
		{
			s.m[l] = i ? s.m[l] : 0;
			s.m[l] |= (all || fpu_isden(s.v[i][l]) ? fpu_marked(i + 1, l) : 0) << i;
		}
	}
	s.fs = fpscr, s.crf = get_cr();
	return s;
}
static void load(const fstate& s)
{
	for (u32 i = 0; i < 4; i++)
	{
		ps_set_raw(i + 1, s.v[i][0], s.v[i][1]);
		for (u32 l = 0; l < 2; l++)
			fpu_mark(i + 1, l, (s.m[l] >> i) & 1);
	}
	fpscr_write(s.fs);
	set_cr(s.crf);
}

static int fpu_tests()
{
	static const u16 x63[] = { 18, 20, 21, 25, 28, 29, 30, 31, 26, 12 };
	static const u16 x59[] = { 18, 20, 21, 25, 28, 29, 30, 31, 24 };
	static const u16 x4[] = { 18, 20, 21, 25, 28, 29, 30, 31, 24, 26, 23, 10, 11, 12, 13, 14, 15, 72, 40, 264, 136, 528, 560, 592, 624, 0, 32, 64, 96 };
	const u32 n63 = sizeof(x63) / 2, n59 = sizeof(x59) / 2, n4 = sizeof(x4) / 2;
	int fails = 0;
	gc_reset(0x80003100);
	msr_write(msr | MSR_FP);
	gc_ctx()->spr_hid2 |= 0xA0000000;
	mtag_update();
	for (u32 i = 0; i < 400000; i++)
	{
		u32 k = fz_rnd() % (n63 + n59 + n4);
		u32 xo = k < n63 ? x63[k] : k < n63 + n59 ? x59[k - n63]
		                                          : x4[k - n63 - n59];
		u32 op = (k < n63 ? 63u : k < n63 + n59 ? 59u
		                                        : 4u)
		         << 26 | xo << 1;
		const bool cmp = (op >> 26) == 4 && !(xo & ~96u), mv = (op >> 26) == 4 && xo >= 40 && xo < 528;
		op |= 1 << 21 | 3 << 11;
		if (cmp)
			op = (op & ~(1 << 21)) | 2 << 23;
		if (!mv && xo != 24 && xo != 26 && xo != 12)
			op |= 2 << 16;
		if (xo < 32 && xo != 24 && xo != 26 && !cmp && (xo >= 22 || ((op >> 26) == 4 && xo >= 10 && xo <= 15)))
			op |= 4 << 6;
		if (xo == 25 || ((op >> 26) == 4 && (xo == 12 || xo == 13)))
			op &= ~(31 << 11);
		if ((op >> 26) == 4 && xo == 12)
			op |= 2 << 16;
		fstate in;
		for (u32 r = 0; r < 4; r++)
		{
			in.v[r][0] = operand();
			in.v[r][1] = (fz_rnd() & 3) ? fpu_ps1(in.v[r][0]) : fpu_ps1(operand());
		}
		in.m[0] = fz_rnd() & 15, in.m[1] = fz_rnd() & 15;
		//mostly no enables , a ve..xe result would go to the exception either way
		in.fs = (fz_rnd() & 3) ? 0 : fz_rnd() & 3;
		if (!(fz_rnd() & 7))
			in.fs = fz_rnd() & 0x9FF8F0FF;
		in.crf = fz_rnd();
		load(in);
		in = save(true);
		pc = 0x80003100, npc = pc + 4;
		cpu_op_table[gisa::decode(op)](op);
		fstate a = save(false);
		load(in);
		fpu_op(op);
		fstate b = save(false);
		if (memcmp(&a, &b, sizeof(a)) != 0 && fails++ < 8)
		{
			printf("FAIL %s:%d : %s %08X fpscr %08X : %08X , %08X\n", __FILE__, __LINE__, gisa::desc(gisa::decode(op)).name, op, in.fs, a.fs, b.fs);
			for (u32 r = 0; r < 4; r++)
				printf("  f%u %016llX %016llX -> %016llX %016llX , %016llX %016llX\n", r + 1, (unsigned long long)in.v[r][0], (unsigned long long)in.v[r][1], (unsigned long long)a.v[r][0], (unsigned long long)a.v[r][1], (unsigned long long)b.v[r][0], (unsigned long long)b.v[r][1]);
		}
	}
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(fpu, fpu_tests);
