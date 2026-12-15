//lift_brls module : branch / cr / spr / load-store lifters . the differential fuzz (jit_fuzz.h) on every op the
//module lifts , w/ edge values (ctr 0/1 , rA0 = 0 , unaligned , 0xC dcbz , user mode , the spr lists) , straight
//line sequences , and whole programs (loops , calls , indirect branches , mmio / gather pipe at constant addresses)
//under --cpu irint against the interpreter w/ an event at every point
#include "unit.h"
#include "jit_fuzz.h"
#include "gc/gc.h"
#include "gc/cpu_if.h"
#include "gc/sched.h"
#include "gc/jit/lift.h"
#include "gc/jit/cpu_irint.h"
#include "gc/jit/region.h"
#include "gc/mem/gpipe.h"
#include "gc/gekko/cpu_ops_common.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

//---- encodings ----
#define I_B_SELF 0x48000000
static u32 e_d(u32 p, u32 dd, u32 a, s32 imm)
{
	return (p << 26) | (dd << 21) | (a << 16) | ((u32)imm & 0xFFFF);
}
static u32 e_x(u32 dd, u32 a, u32 b, u32 xo)
{
	return (31u << 26) | (dd << 21) | (a << 16) | (b << 11) | (xo << 1);
}
#define ADDI(dd, a, i) e_d(14, dd, a, i)
#define ADDIS(dd, a, i) e_d(15, dd, a, i)
#define ORI(a, s, i) e_d(24, s, a, i)
#define CMPWI(f, a, i) e_d(11, (f) << 2, a, i)
#define LWZ(dd, a, i) e_d(32, dd, a, i)
#define LWZU(dd, a, i) e_d(33, dd, a, i)
#define STW(s, a, i) e_d(36, s, a, i)
#define STWU(s, a, i) e_d(37, s, a, i)
#define STB(s, a, i) e_d(38, s, a, i)
#define STH(s, a, i) e_d(44, s, a, i)
#define LHZ(dd, a, i) e_d(40, dd, a, i)
static u32 e_spr(u32 xo, u32 r, u32 n)
{
	return e_x(r, n & 31, n >> 5, xo);
}
#define MTSPR(n, s) e_spr(467, s, n)
#define MFSPR(dd, n) e_spr(339, dd, n)
#define MFTB(dd, n) e_spr(371, dd, n)
#define BC(bo, bi, disp) ((16u << 26) | ((bo) << 21) | ((bi) << 16) | ((u32)(disp) & 0xFFFC))
#define B(disp) ((18u << 26) | ((u32)(disp) & 0x3FFFFFC))
#define BL(disp) (B(disp) | 1)
#define BCLR(bo, bi, lk) ((19u << 26) | ((bo) << 21) | ((bi) << 16) | (16 << 1) | (lk))
#define BCCTR(bo, bi, lk) ((19u << 26) | ((bo) << 21) | ((bi) << 16) | (528 << 1) | (lk))

//---- the module's ops ----
static bool mine(u32 g)
{
	static lift_tab t;
	static bool ready;
	if (!ready)
	{
		lift_brls_reg(t);
		ready = true;
	}
	return t.f[g] != 0 && fz_safe(g);
}

//spr numbers the lifters take (+ a few they leave to interp) , both directions
static const u16 sprs[] = { SPR_XER, SPR_LR, SPR_CTR, SPR_DSISR, SPR_DAR, SPR_DEC, SPR_SDR1, SPR_SRR0, SPR_SRR1, SPR_TBRL, SPR_TBRU, SPR_SPRG0, SPR_SPRG3, SPR_EAR, SPR_PVR, SPR_IBAT0U, SPR_DBAT0U + 7, SPR_GQR0, SPR_GQR0 + 5, SPR_HID2, SPR_DMAU, SPR_UMMCR0, SPR_UPMC4, SPR_MMCR0, SPR_PMC1, SPR_SIA, SPR_HID0, SPR_HID1, SPR_IABR, SPR_DABR, SPR_L2CR, SPR_ICTC, SPR_THRM3, SPR_THRM1 };
static const u16 msprs[] = { SPR_XER, SPR_LR, SPR_CTR, SPR_DSISR, SPR_DAR, SPR_SDR1, SPR_SRR0, SPR_SRR1, SPR_SPRG0, SPR_SPRG2, SPR_EAR, SPR_PVR, SPR_IBAT0U + 3, SPR_DBAT0U, SPR_DMAU, SPR_MMCR0, SPR_PMC4, SPR_SIA, SPR_MMCR1, SPR_HID1, SPR_IABR, SPR_DABR, SPR_L2CR, SPR_ICTC, SPR_THRM3, SPR_THRM2 };

static u32 set_spr(u32 w, u32 n)
{
	return (w & ~(0x3FFu << 11)) | ((n & 31) << 16) | ((n >> 5) << 11);
}

static void tw_brls(u32 gop, u32* w, u32 it)
{
	gc_context* c = gc_ctx();
	u32 r = fz_rnd();
	const gisa::op_desc& o = gisa::desc(gop);
	//ctr around 0 , cr bits as they are
	if (it % 3 == 0)
		c->spr_ctr = r & 3;
	switch (gop)
	{
	case gisa::GOP_mfspr:
		*w = set_spr(*w, sprs[r % (sizeof(sprs) / 2)]);
		break;
	case gisa::GOP_mtspr:
		*w = set_spr(*w, msprs[r % (sizeof(msprs) / 2)]);
		break;
	case gisa::GOP_dcbz:
		//cache inhibited : alignment exception
		if (it % 5 == 1)
			gpr[(*w >> 16) & 31] = 0xC0100000 + (r & 0xFFE0);
		break;
	case gisa::GOP_bcx:
		//bc to the next insn (both ways the same) now and then
		if (it % 7 == 3)
			*w = (*w & ~0xFFFFu) | 4;
		break;
	}
	//supervisor ops / sprs in user mode : interp raises
	if (it % 4 == 2)
	{
		msr |= MSR_PR;
		mtag_update();
	}
	//d form w/ rA0 = 0 : a constant ea in low ram (the mmio / gather pipe paths are the programs')
	if ((it % 6) == 5 && (o.flags & (gisa::F_LOAD | gisa::F_STORE)) && !(o.mem & (gisa::MF_X | gisa::MF_UPD)) && gisa::has(gop, gisa::K_rA0) && gisa::has(gop, gisa::K_d))
	{
		*w &= ~(31u << 16);
		if (o.flags & gisa::F_STORE)
			*w = (*w & ~0xFFFFu) | (0x7000 + (r & 0xF7C));
		else
			*w &= ~0x8000u;
	}
}

static void fz_mine(const fz_cfg& c)
{
	u32 bad = 0;
	for (u32 g = 0; g < gisa::GOP_COUNT; g++)
		if (mine(g))
			bad += fz_op(g, c);
	if (bad)
		printf("jit_brls : %u op mismatches\n", bad);
	fails += bad;
}

//sequences of the module's straight line ops (branches go into whole programs below) w/ some integer ops
static void fz_seqs(const fz_cfg& c)
{
	static u32 ops[gisa::GOP_COUNT];
	u32 n = 0;
	for (u32 g = 0; g < gisa::GOP_COUNT; g++)
	{
		const gisa::op_desc& o = gisa::desc(g);
		if (!mine(g) || (o.flags & (gisa::F_BRANCH | gisa::F_FPU | gisa::F_PS | gisa::F_ENDBLK)))
			continue;
		if (g == gisa::GOP_dcbz || g == gisa::GOP_lwarx || g == gisa::GOP_stwcx_dot || (o.mem & gisa::MF_EC))
			continue;
		ops[n++] = g;
	}
	static const u32 ints[] = { gisa::GOP_addi, gisa::GOP_addis, gisa::GOP_ori, gisa::GOP_addx, gisa::GOP_cmpi, gisa::GOP_rlwinmx };
	for (u32 i = 0; i < sizeof(ints) / 4; i++)
		ops[n++] = ints[i];
	u32 bad = 0;
	for (u32 len = 2; len <= 64; len *= 2)
		bad += fz_seq(ops, n, len, c);
	if (bad)
		printf("jit_brls : %u sequence mismatches\n", bad);
	fails += bad;
}

//---- whole programs , --cpu irint vs the interpreter ----
//li / lis as constants (the integer module may not lift them yet) : the constant ea paths
static bool l_li(lctx& L)
{
	if ((L.op >> 16) & 31)
		return false;
	u32 v = (u32)(s32)(s16)L.op;
	if (L.gop == gisa::GOP_addis)
		v <<= 16;
	l_wr(L, s_gpr((L.op >> 21) & 31), l_k32(L, v));
	return true;
}

static u32 ev_pc, ev_r3, ev_n;
static u64 ev_cyc;
static void ev_cb(u32 param, u32 late)
{
	ev_pc = pc;
	ev_r3 = gpr[3];
	ev_cyc = sched_now();
	ev_n++;
}
struct run_res
{
	u32 gprs[32];
	u32 crw, ctr_, lr_, xer_, pc_, gpfill;
	u32 ev_pc, ev_r3, ev_n;
	u64 ev_cyc, cyc;
	u8 gpbuf[GP_BUF_SIZE];
	u8 ram[0x400];
};
#define P0 0x80003100
#define DATA 0x80100000
static run_res run_prog(cpu_if* core, const u32* code, u32 n, u64 at)
{
	cpu_if* old = cpu;
	cpu = core;
	gc_reset(P0);
	for (u32 i = 0; i < n; i++)
		g_w32((P0 & 0x01FFFFFF) + i * 4, code[i]);
	for (u32 i = 0; i < 0x400; i += 4)
		g_w32((DATA & 0x01FFFFFF) + i, i * 0x01010101u);
	//the program exception vector (tw , invalid ops) : r3 += 100 ; b .
	static const u32 vec[] = { 0x38630064, I_B_SELF };
	for (u32 i = 0; i < 2; i++)
		g_w32(0x700 + i * 4, vec[i]);
	gpr[3] = 0;
	ev_pc = ev_r3 = ev_n = 0;
	ev_cyc = 0;
	sched_add(sched_now() + at, ev_cb, 0);
	gc_set_test_mode(true, 100000);
	cpu->run();
	gc_set_test_mode(false, 0);
	run_res r;
	memset(&r, 0, sizeof(r));
	memcpy(r.gprs, gpr, sizeof(r.gprs));
	r.crw = get_cr();
	r.ctr_ = ctr;
	r.lr_ = lr;
	r.xer_ = get_xer();
	r.pc_ = pc;
	r.gpfill = gc_ctx()->gp_fill;
	memcpy(r.gpbuf, gc_ctx()->gp_buf, GP_BUF_SIZE);
	for (u32 i = 0; i < 0x400; i++)
		r.ram[i] = g_r8((DATA & 0x01FFFFFF) + i);
	r.ev_pc = ev_pc;
	r.ev_r3 = ev_r3;
	r.ev_n = ev_n;
	r.ev_cyc = ev_cyc;
	r.cyc = sched_now();
	cpu = old;
	gc_reset(P0);
	return r;
}
static bool same(const char* name, const jit_profile* p, u64 at, const run_res& a, const run_res& b)
{
	if (memcmp(&a, &b, sizeof(a)) == 0)
		return true;
	printf("  %s (%s , event at %llu) :\n", name, p->name, (unsigned long long)at);
	printf("    interp ev %08X r3 %X n %u cyc %llu , pc %08X r3 %X r4 %X r5 %X ctr %X lr %X cr %08X cyc %llu\n", a.ev_pc, a.ev_r3, a.ev_n, (unsigned long long)a.ev_cyc, a.pc_, a.gprs[3], a.gprs[4], a.gprs[5], a.ctr_, a.lr_, a.crw, (unsigned long long)a.cyc);
	printf("    irint  ev %08X r3 %X n %u cyc %llu , pc %08X r3 %X r4 %X r5 %X ctr %X lr %X cr %08X cyc %llu\n", b.ev_pc, b.ev_r3, b.ev_n, (unsigned long long)b.ev_cyc, b.pc_, b.gprs[3], b.gprs[4], b.gprs[5], b.ctr_, b.lr_, b.crw, (unsigned long long)b.cyc);
	for (u32 i = 0; i < 32; i++)
		if (a.gprs[i] != b.gprs[i])
			printf("    r%u : %X / %X\n", i, a.gprs[i], b.gprs[i]);
	if (memcmp(a.ram, b.ram, sizeof(a.ram)) || a.gpfill != b.gpfill || memcmp(a.gpbuf, b.gpbuf, sizeof(a.gpbuf)))
		printf("    memory / gather pipe differ\n");
	return false;
}

struct prog
{
	const char* name;
	u32 n;
	u32 code[32];
};
//P0 relative branch displacements are in bytes from the branch
static const prog progs[] = {
	//li r5,50 ; mtctr r5 ; loop: addi r3,r3,1 ; bdnz loop ; b .
	{ "bdnz", 5, { ADDI(5, 0, 50), MTSPR(SPR_CTR, 5), ADDI(3, 3, 1), BC(16, 0, -4), I_B_SELF } },
	//li r4,30 ; loop: addi r3,r3,3 ; addi r4,r4,-1 ; cmpwi cr2,r4,0 ; bne cr2,loop ; bdz +8 (ctr 0 -> -1 , not taken) ; addi r3,r3,1 ; b .
	{ "bne", 8, { ADDI(4, 0, 30), ADDI(3, 3, 3), ADDI(4, 4, -1), CMPWI(2, 4, 0), BC(4, 10, -12), BC(18, 0, 8), ADDI(3, 3, 1), I_B_SELF } },
	//bdnzf cr0.eq both conditions : li r5,9 ; mtctr r5 ; loop : addi r3,r3,1 ; cmpwi r3,5 ; bdnzf eq,loop ; b .
	{ "bdnzf", 6, { ADDI(5, 0, 9), MTSPR(SPR_CTR, 5), ADDI(3, 3, 1), CMPWI(0, 3, 5), BC(0, 2, -8), I_B_SELF } },
	//calls : bl f ; addi r3,r3,1 ; bl f ; b . ; f: addi r3,r3,10 ; mflr r6 ; blr
	{ "bl/blr", 7, { BL(16), ADDI(3, 3, 1), BL(8), I_B_SELF, ADDI(3, 3, 10), MFSPR(6, SPR_LR), BCLR(20, 0, 0) } },
	//indirect : lis r7,0x8000 ; ori r7,r7,0x3118 ; mtctr r7 ; bctrl ; b . ; (0x3114) b . ; (0x3118) addi r3,r3,5 ; li r8,1 ; cmpwi r8,1 ; beqlr
	{ "bctrl/beqlr", 10, { ADDIS(7, 0, 0x8000), ORI(7, 7, 0x3118), MTSPR(SPR_CTR, 7), BCCTR(20, 0, 1), I_B_SELF, I_B_SELF, ADDI(3, 3, 5), ADDI(8, 0, 1), CMPWI(0, 8, 1), BCLR(12, 2, 0) } },
	//conditional bclrl / bcctr not taken then taken : li r3,0 ; cmpwi r3,1 ; beqlrl (no) ; lis r9,0x8000 ; ori r9,r9,0x3128 ; mtctr r9 ; bnectr ; b . ; b . ; (0x3124) b . ; (0x3128)? see below
	{ "bcctr", 11, { ADDI(3, 0, 0), CMPWI(0, 3, 1), BCLR(12, 2, 1), ADDIS(9, 0, 0x8000), ORI(9, 9, 0x3124), MTSPR(SPR_CTR, 9), BCCTR(4, 2, 0), I_B_SELF, I_B_SELF, ADDI(3, 3, 7), I_B_SELF } },
	//copy loop w/ update forms : lis r10,0x8010 ; addi r11,r10,0x200 ; li r5,16 ; mtctr r5 ; addi r10,r10,-4 ; addi r11,r11,-4 ;
	//loop: lwzu r6,4(r10) ; stwu r6,4(r11) ; add r3,r3,r6 ; bdnz loop ; b .
	{ "copy", 11, { ADDIS(10, 0, 0x8010), ADDI(11, 10, 0x200), ADDI(5, 0, 16), MTSPR(SPR_CTR, 5), ADDI(10, 10, -4), ADDI(11, 11, -4), LWZU(6, 10, 4), STWU(6, 11, 4), e_x(3, 3, 6, 266), BC(16, 0, -12), I_B_SELF } },
	//gather pipe / mmio at constant addresses : lis r3,0xCC01 ; li r4,0x61 ; stw r4,-0x8000(r3) ; sth r4,-0x8000(r3) ; stb r4,-0x7FFC(r3) ;
	//lis r5,0xCC00 ; lhz r6,0x2000(r5) ; lhz r7,0x202C(r5) ; li r3,0 ; b .
	{ "gp/mmio", 10, { ADDIS(3, 0, 0xCC01), ADDI(4, 0, 0x61), STW(4, 3, -0x8000), STH(4, 3, -0x8000), STB(4, 3, -0x7FFC), ADDIS(5, 0, 0xCC00), LHZ(6, 5, 0x2000), LHZ(7, 5, 0x202C), ADDI(3, 0, 0), I_B_SELF } },
	//time mid block : addi x2 ; mftb r5 ; addi ; mfdec r6 ; mftbu r7 ; mfspr r8,tbl ; b .
	{ "time", 8, { ADDI(3, 3, 1), ADDI(3, 3, 1), MFTB(5, SPR_TBRL), ADDI(3, 3, 1), MFSPR(6, SPR_DEC), MFTB(7, SPR_TBRU), MFSPR(8, SPR_TBRL), I_B_SELF } },
};

static void t_progs()
{
	cpu_if* ir = GetIrint();
	//w/ ngc_unit --cpu irint it is the running core already
	bool own = cpu != ir;
	CHECK(!own || ir->init());
	lift_fn* o_addi = lift_table.f[gisa::GOP_addi];
	lift_fn* o_addis = lift_table.f[gisa::GOP_addis];
	const jit_profile* profs[] = { &kIrint, &kIrintNoOpt, &kIrintInterp, &kIrintFull };
	for (u32 li = 0; li < 2; li++)
	{
		//the integer module's li/lis lifters (if any) , then constants
		if (li)
		{
			lift_table.f[gisa::GOP_addi] = l_li;
			lift_table.f[gisa::GOP_addis] = l_li;
		}
		for (u32 pi = 0; pi < 4; pi++)
		{
			irint_set_profile(profs[pi]);
			for (u32 k = 0; k < sizeof(progs) / sizeof(progs[0]); k++)
			{
				const prog& p = progs[k];
				for (u64 at = 1; at < 220; at += (at < 40 ? 1 : 7))
				{
					run_res a = run_prog(GetInterpreter(), p.code, p.n, at);
					run_res b = run_prog(ir, p.code, p.n, at);
					if (!same(p.name, profs[pi], at, a, b))
					{
						fails++;
						break;
					}
				}
			}
		}
	}
	lift_table.f[gisa::GOP_addi] = o_addi;
	lift_table.f[gisa::GOP_addis] = o_addis;
	irint_set_profile(0);
	if (own)
		ir->term();
}

//---- code written over code that already ran : the cache's entry check (rc_same) is the only invalidation ----
//F (P0+0x80) : addi r3,r3,1 ; blr . called , rewritten to addi r3,r3,2 , called again : r3 3 , a stale entry
#define SMC_F 0x80003180
#define SMC_NEW 0x38630002
static u32 smc_r3;
static u64 smc_stale;
static void smc_run(cpu_if* core, const u32* code, u32 n, u32 again)
{
	cpu_if* old = cpu;
	cpu = core;
	gc_reset(P0);
	for (u32 i = 0; i < n; i++)
		g_w32((P0 & 0x01FFFFFF) + i * 4, code[i]);
	g_w32(SMC_F & 0x01FFFFFF, ADDI(3, 3, 1));
	g_w32((SMC_F & 0x01FFFFFF) + 4, BCLR(20, 0, 0));
	gpr[3] = 0;
	u64 st = irint_st.stale;
	gc_set_test_mode(true, 100000);
	cpu->run();
	if (again)
	{
		//1 : F rewritten as a dma / loader would (gmem_dirty) , then the same code again
		static const u8 w[4] = { SMC_NEW >> 24, (SMC_NEW >> 16) & 0xFF, (SMC_NEW >> 8) & 0xFF, SMC_NEW & 0xFF };
		if (again == 1)
			g_copy_in(SMC_F & 0x01FFFFFF, w, 4);
		pc = P0;
		cpu->run();
	}
	gc_set_test_mode(false, 0);
	smc_r3 = gpr[3];
	smc_stale = irint_st.stale - st;
	cpu = old;
	gc_reset(P0);
}

static void t_smc()
{
	cpu_if* ir = GetIrint();
	bool own = cpu != ir;
	CHECK(!own || ir->init());
	//lis r4,0x3863 ; ori r4,r4,2 ; lis r5,0x8000 ; ori r5,r5,0x3180 ; stw r4,0(r5)
#define SMC_ST ADDIS(4, 0, SMC_NEW >> 16), ORI(4, 4, SMC_NEW & 0xFFFF), ADDIS(5, 0, 0x8000), ORI(5, 5, SMC_F & 0xFFFF), STW(4, 5, 0)
	//bl F ; <store> ; bl F ; b .
	static const u32 plain[] = { BL(0x80), SMC_ST, BL(0x80 - 0x18), I_B_SELF };
	//bl F ; <store> ; dcbst 0,r5 ; sync ; icbi 0,r5 ; isync ; bl F ; b .
	static const u32 synced[] = { BL(0x80), SMC_ST, e_x(0, 0, 5, 54), 0x7C0004AC, e_x(0, 0, 5, 982), 0x4C00012C, BL(0x80 - 0x28), I_B_SELF };
	//bl F ; b . , run , F rewritten by a dma , run again
	static const u32 dma[] = { BL(0x80), I_B_SELF };
	//a region storing over its own later word w/o isync : <store to P0+0x14> ; addi r3,r3,1 (the target) ; b . , twice .
	//irint runs the words the region was compiled from till its next entry (the entry check) , the interpreter the new
	//one at once : 1+2 vs 2+2 . hw w/o isync may run either (prefetch) , the one known divergence , pinned
	static const u32 self[] = { ADDIS(4, 0, SMC_NEW >> 16), ORI(4, 4, SMC_NEW & 0xFFFF), ADDIS(5, 0, 0x8000), ORI(5, 5, 0x3114), STW(4, 5, 0), ADDI(3, 3, 1), I_B_SELF };
#undef SMC_ST
	struct smc_case
	{
		const char* name;
		const u32* code;
		u32 n;
		u32 again;
		u32 r3, r3_ir;
		bool stale;
	};
	static const smc_case cases[] = {
		{ "plain stw", plain, sizeof(plain) / 4, 0, 3, 3, true },
		{ "dcbst/icbi/isync", synced, sizeof(synced) / 4, 0, 3, 3, true },
		{ "dma", dma, sizeof(dma) / 4, 1, 3, 3, true },
		{ "own later word", self, sizeof(self) / 4, 2, 4, 3, true },
	};
	const jit_profile* profs[] = { &kIrint, &kIrintNoOpt, &kIrintInterp, &kIrintFull };
	for (u32 pi = 0; pi < 4; pi++)
	{
		irint_set_profile(profs[pi]);
		for (u32 k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
		{
			const smc_case& s = cases[k];
			smc_run(GetInterpreter(), s.code, s.n, s.again);
			u32 r_a = smc_r3;
			smc_run(ir, s.code, s.n, s.again);
			u32 r_b = smc_r3;
			if (r_a != s.r3 || r_b != s.r3_ir || (s.stale && smc_stale == 0))
			{
				printf("  smc %s (%s) : r3 interp %u irint %u (want %u , %u) , %llu stale\n", s.name, profs[pi]->name, r_a, r_b, s.r3, s.r3_ir, (unsigned long long)smc_stale);
				fails++;
			}
		}
	}
	irint_set_profile(0);
	if (own)
		ir->term();
}

//the lifters cover what they say : no interp node for a lifted op
static void t_cover()
{
	static const u32 lifted[] = { B(8), BL(8), BC(12, 2, 8), BC(16, 0, -4), BCLR(20, 0, 0), BCLR(12, 1, 1), BCCTR(20, 0, 1), MTSPR(SPR_LR, 3), MFSPR(4, SPR_XER), MTSPR(SPR_XER, 4), MFTB(5, SPR_TBRL), MFSPR(5, SPR_DEC), MFSPR(5, SPR_SPRG1), MTSPR(SPR_SRR0, 5), LWZU(6, 10, 4), STWU(6, 11, 4), e_x(4, 5, 6, 534), e_x(4, 5, 6, 918), e_x(4, 5, 6, 20), e_x(4, 5, 6, 150) | 1, 0x4C421382, 0x7C800026, 0x7C8FF120, 0x7F800400, 0xB8610010, 0xBC610010, 0x7C8534AA, 0x7C8535AA, 0x7C0004AC, 0x4C00012C, 0x7C0537EC, 0x7C0537AC };
	static nfn f;
	static nir_arena* ar;
	char err[256];
	if (!ar)
		ar = nir_arena_new();
	f.ar = ar;
	lift_init();
	for (u32 i = 0; i < sizeof(lifted) / 4; i++)
	{
		g_w32((P0 & 0x01FFFFFF), lifted[i]);
		g_w32((P0 & 0x01FFFFFF) + 4, I_B_SELF);
		u32 g = gisa::decode(lifted[i]);
		CHECK(g != gisa::GOP_INVALID && mine(g));
		rgn_form(f, P0, kIrintNoOpt, 0);
		bool ok = pm_run(f, kIrintNoOpt, err, sizeof(err));
		CHECK(ok);
		u32 ni = 0;
		for (u32 s = 0; ok && s < f.nseq; s++)
			ni += f.n[f.seq[s]].op == OP_interp;
		if (ni || !ok)
			printf("  %08X (%s) went through interp\n", lifted[i], gisa::desc(g).name);
		CHECK(ni == 0);
	}
}

static int t_jit_brls()
{
	fails = 0;
	gc_reset(P0);
	t_cover();
	fz_cfg c;
	fz_default(c);
	c.iters = 300;
	static const jit_pass* const pipe_slot[] = { &P_lift };
	static const jit_profile slot = { "irint_slot", GISA_BLK_CAP, 1, false, false, false, true, 0, pipe_slot, 1 };
	c.prof[2] = &kIrintFull;
	c.prof[3] = &slot;
	c.nprof = 4;
	c.tweak = tw_brls;
	fz_mine(c);
	c.iters = 150;
	c.tweak = 0;
	fz_seqs(c);
	gc_reset(P0);
	t_progs();
	gc_reset(P0);
	t_smc();
	gc_reset(P0);
	return fails;
}
UNIT_TEST(jit_brls, t_jit_brls);
