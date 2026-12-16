//nir core (P1) : op rows , region former , text form round trip , validator , irint basics , --cpu irint vs the
//interpreter on event boundaries
#include "unit.h"
#include "gc/gc.h"
#include "gc/cpu_if.h"
#include "gc/sched.h"
#include "gc/jit/nir.h"
#include "gc/jit/region.h"
#include "gc/jit/lift.h"
#include "gc/jit/irint.h"
#include "gc/jit/cpu_irint.h"
#include "gc/gekko/cpu_ops_common.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define I_ADDI_R3_1 0x38630001
#define I_B_SELF 0x48000000

static nir_arena* ar;
static irx* X;
static char buf[1 << 16], buf2[1 << 16], err[256];

static void put_code(u32 pc0, const u32* code, u32 n)
{
	for (u32 i = 0; i < n; i++)
		g_w32((pc0 & 0x01FFFFFF) + i * 4, code[i]);
}

//---- op rows ----
static void t_rows()
{
	CHECK((u32)OP_g_addi == (u32)gisa::GOP_addi && (u32)OP_g_invalid == (u32)gisa::GOP_INVALID);
	for (u32 i = 0; i < OP_COUNT; i++)
	{
		const char* n = op_name(i);
		CHECK(op_find(n, strlen(n)) == i);
		CHECK(kOps[i].lvl == (i < OP_M_FIRST ? L_G : i < OP_H_FIRST ? L_M
		                                                            : L_H));
	}
	const op_info& c = kOps[OP_cbr];
	CHECK(c.na == 3 && c.nr == 0 && c.ak[0] == AK_VAL && c.at[0] == T_I1 && c.ak[1] == AK_BLK && (c.fl & OF_TERM));
	const op_info& k = kOps[OP_const];
	CHECK(k.na == 1 && k.ak[0] == (AK_IMM | AK_OPT) && k.at[0] == T_I64 && k.nr == 1 && k.rt[0] == T_ANY && k.eval);
	CHECK(kOps[OP_interp].eval == 0 && kOps[OP_crbit].eval != 0);
	//operand words
	opnd v = mk_val(1234, 1);
	CHECK(okind(v) == K_VAL && val_id(v) == 1234 && val_res(v) == 1);
	CHECK(imm_val(mk_imm(-5)) == -5 && imm_val(mk_imm(IMM_MAX)) == IMM_MAX && imm_val(mk_imm(IMM_MIN)) == IMM_MIN);
	CHECK(okind(mk_slot(S_CR + 3)) == K_SLOT && slot_of(mk_slot(S_CR + 3)) == S_CR + 3);
	char sn[16];
	for (u32 s = 0; s < S_GUEST_END; s++)
	{
		slot_name(s, sn);
		CHECK(slot_find(sn, strlen(sn)) == s && slot_inf(s).ty != T_NONE);
	}
	CHECK(slot_find("s7", 2) == S_SYN0 + 7);
}

//---- region former ----
static void t_form()
{
	nfn f;
	f.ar = ar;
	//addi ; bne +8 ; addi ; b -12 (back to the bne) ; addi
	static const u32 code[] = { I_ADDI_R3_1, 0x40820008, I_ADDI_R3_1, 0x4BFFFFF4, I_ADDI_R3_1, I_B_SELF };
	put_code(0x80003100, code, 6);
	rgn_form(f, 0x80003100, kIrint, 0);
	CHECK(f.nb == 1 && f.ng == 2 && f.b[0].ng == 2 && f.b[0].tpc == 0x8000310C && f.b[0].fpc == 0x80003108);
	CHECK(f.b[0].succ[0] == NIR_NOBLK && f.b[0].succ[1] == NIR_NOBLK && (f.props & P_GIR));
	CHECK(f.g[1].gop == gisa::GOP_bcx && f.g[1].ofs == 1 && f.n[f.seq[1]].op == OP_g_bcx);
	CHECK(nir_validate(f, err, sizeof(err)));
	//full : the bc's both ways , b -12 back to the bc's block (mid block -> not a head , leaves) ...
	rgn_form(f, 0x80003100, kIrintFull, 0);
	CHECK(f.nb == 3);
	CHECK(rgn_blk_at(f, 0x8000310C) == 1 && rgn_blk_at(f, 0x80003108) == 2);
	CHECK(f.b[0].succ[0] == 1 && f.b[0].succ[1] == 2);
	//b2 (addi ; b -12) goes on through b1's head (one interpreter block , b1's insn is in the region twice)
	CHECK(f.b[2].ng == 2 && f.b[2].tpc == 0x80003100 && f.b[2].fpc == 0 && f.b[2].succ[0] == 0);
	CHECK(nir_validate(f, err, sizeof(err)));
	//the cap , exact events
	static u32 many[80];
	for (u32 i = 0; i < 80; i++)
		many[i] = I_ADDI_R3_1;
	put_code(0x80003100, many, 80);
	rgn_form(f, 0x80003100, kIrint, 0);
	CHECK(f.ng == GISA_BLK_CAP && (f.b[0].fl & BF_CAP) && f.b[0].fpc == 0x80003100 + GISA_BLK_CAP * 4);
	rgn_form(f, 0x80003100, kIrint, RF_EXACT);
	CHECK(f.ng == 1 && (f.b[0].fl & BF_CAP));
	//test mode stops before a 'b .'
	many[3] = I_B_SELF;
	put_code(0x80003100, many, 4);
	rgn_form(f, 0x80003100, kIrint, RF_STOPB);
	CHECK(f.ng == 3 && (f.b[0].fl & BF_STOPB) && f.b[0].fpc == 0x8000310C);
	rgn_form(f, 0x80003100, kIrint, 0);
	CHECK(f.ng == 4 && f.b[0].tpc == 0x8000310C);
}

//---- text form ----
static bool roundtrip(const char* text, bool valid)
{
	nfn f;
	nfn_init(f, ar);
	if (!nir_parse(f, text, err, sizeof(err)))
	{
		printf("parse: %s\n", err);
		return false;
	}
	cfg_build(f);
	bool v = nir_validate(f, err, sizeof(err));
	if (v != valid)
	{
		printf("validate %s (want %s): %s\n", v ? "ok" : "failed", valid ? "ok" : "a failure", err);
		return false;
	}
	nir_print(f, buf, sizeof(buf));
	nfn g;
	nfn_init(g, ar);
	//f's arena is reused , print it first
	strcpy(buf2, buf);
	if (!nir_parse(g, buf2, err, sizeof(err)))
	{
		printf("reparse: %s\n", err);
		return false;
	}
	nir_print(g, buf, sizeof(buf));
	if (strcmp(buf, buf2) != 0)
	{
		printf("round trip differs:\n%s----\n%s", buf2, buf);
		return false;
	}
	return true;
}

static const char* m_diamond =
"rgn @80003100 mtag=0x0081 props=0xA\n"
"b0 @80003100 succ=b1,b2\n"
"  %0 = gblk aux=0x80003100\n"
"  %1:cr4 = ld_slot cr0\n"
"  %2:i1 = crbit %1, #2\n"
"  %3 = cbr %2, b1, b2\n"
"b1 @00000000 succ=b3,-\n"
"  %4:i32 = ld_slot r4\n"
"  %5 = br b3\n"
"b2 @00000000 succ=b3,-\n"
"  %6:i32 = const aux=0x12345678\n"
"  %7:i64 = const $0x123456789A\n"
"  %8 = br b3\n"
"b3 @00000000 succ=-,-\n"
"  %9:i32 = phi [%4, %6]\n"
"  %10:i32 = st_slot r3, %9\n"
"  %11:cr4 = crins %1, %2, #0\n"
"  %12:cr4 = st_slot cr1, %11\n"
"  %16:i32 = add %9, #1\n"
"  %17:i1 = cmpeq %16, $0xCAFF\n"
"  %18:i1 = st_slot ca, %17\n"
"  %13:i32 = select %2, #-7, %16\n"
"  %14:i32 = st_slot r5, %13\n"
"  %15 = exit_ind %9, #3\n";

static void t_text()
{
	CHECK(roundtrip(m_diamond, true));
	//the G form and a lifted (interp) region print / parse / print the same
	nfn f;
	f.ar = ar;
	static const u32 code[] = { I_ADDI_R3_1, 0x7C632214, 0x40820008, I_ADDI_R3_1 };
	put_code(0x80003100, code, 4);
	rgn_form(f, 0x80003100, kIrintFull, 0);
	nir_print(f, buf2, sizeof(buf2));
	static char g_text[1 << 16];
	strcpy(g_text, buf2);
	CHECK(roundtrip(g_text, true));
	rgn_form(f, 0x80003100, kIrintFull, 0);
	CHECK(pm_run(f, kIrintInterp, err, sizeof(err)));
	cfg_build(f);
	CHECK(nir_validate(f, err, sizeof(err)));
	nir_print(f, buf2, sizeof(buf2));
	static char m_text[1 << 16];
	strcpy(m_text, buf2);
	CHECK(roundtrip(m_text, true));
	CHECK(strstr(m_text, "= interp aux=0x38630001 gi=0") != 0 && strstr(m_text, "= exit_npc #0") != 0);
}

//---- validator ----
//text t must parse and fail validation w/ want
static bool v_bad_text(const char* t, const char* to, const char* want)
{
	nfn f;
	nfn_init(f, ar);
	if (!nir_parse(f, t, err, sizeof(err)))
	{
		printf("v_bad parse: %s\n", err);
		return false;
	}
	cfg_build(f);
	if (nir_validate(f, err, sizeof(err)))
	{
		printf("v_bad: '%s' validated\n", to);
		return false;
	}
	if (!strstr(err, want))
	{
		printf("v_bad: '%s' : %s (want '%s')\n", to, err, want);
		return false;
	}
	return true;
}
//m_diamond w/ one line replaced
static bool v_bad(const char* from, const char* to, const char* want)
{
	char t[4096];
	const char* p = strstr(m_diamond, from);
	if (!p)
	{
		printf("v_bad: no '%s'\n", from);
		return false;
	}
	u32 n = (u32)(p - m_diamond);
	memcpy(t, m_diamond, n);
	strcpy(t + n, to);
	strcat(t, p + strlen(from));
	return v_bad_text(t, to, want);
}
//out of ssa : a phi (the cross block value is its operand) , a plain cross block use
static const char* m_xphi =
"rgn @80004000 mtag=0x0000 props=0x2\n"
"b0 @00000000 succ=b1,-\n"
"  %0:i32 = ld_slot r3\n"
"  %1 = br b1\n"
"b1 @00000000 succ=-,-\n"
"  %2:i32 = phi [%0]\n"
"  %3:i32 = st_slot r4, %2\n"
"  %4 = exit #0 aux=0x80004100\n";
static const char* m_xuse =
"rgn @80004000 mtag=0x0000 props=0x2\n"
"b0 @00000000 succ=b1,-\n"
"  %0:i32 = ld_slot r3\n"
"  %1 = br b1\n"
"b1 @00000000 succ=-,-\n"
"  %3:i32 = st_slot r4, %0\n"
"  %4 = exit #0 aux=0x80004100\n";

static void t_valid()
{
	CHECK(v_bad("%10:i32 = st_slot r3, %9", "%10:i32 = st_slot r3, %13", "before its def"));
	CHECK(v_bad("%2:i1 = crbit %1, #2", "%2:i1 = crbit %11, #2", "doesn't dominate"));
	CHECK(v_bad("%2:i1 = crbit %1, #2", "%2:i32 = crbit %1, #2", "result type"));
	CHECK(v_bad("%4:i32 = ld_slot r4", "%4:i32 = ld_slot cr4", "slot is cr4"));
	CHECK(v_bad("%10:i32 = st_slot r3, %9", "%10:i32 = st_slot r3, %2", "wants i32"));
	CHECK(v_bad("  %5 = br b3\n", "", "0 terminators"));
	CHECK(v_bad("  %5 = br b3\n", "  %5 = br b3\n  %50 = br b3\n", "not last"));
	CHECK(v_bad("%9:i32 = phi [%4, %6]", "%9:i32 = phi [%4]", "preds"));
	CHECK(v_bad("%9:i32 = phi [%4, %6]", "%9:i32 = phi [%6, %4]", "dominate"));
	CHECK(v_bad("  %9:i32 = phi [%4, %6]\n", "  %20:cr4 = copy %1\n  %9:i32 = phi [%4, %6]\n", "not at the block head"));
	CHECK(v_bad("props=0xA", "props=0x2", "not in an ssa region"));
	CHECK(v_bad_text(m_xphi, "phi w/o P_SSA", "not in an ssa region"));
	CHECK(v_bad_text(m_xuse, "cross block use w/o P_SSA", "no cross block values"));
	//h operands only in h regions
	CHECK(v_bad("%16:i32 = add %9, #1", "%16:i32 = add h1.3, #1", "wrong kind"));
	CHECK(v_bad("succ=b3,-\n  %4", "succ=b2,-\n  %4", "succ doesn't match"));
	CHECK(v_bad("%11:cr4 = crins %1, %2, #0", "%11:cr4 = crins %1, %2, %2", "wrong kind"));
	CHECK(v_bad("%0 = gblk aux=0x80003100", "%0 = g_addi aux=0x38630001", "level"));
	CHECK(v_bad("%12:cr4 = st_slot cr1, %11", "%12:cr4 = st_slot cr1, %11.1", "result 1"));
}

//---- irint ----
static void t_irint()
{
	nfn f;
	nfn_init(f, ar);
	CHECK(nir_parse(f, m_diamond, err, sizeof(err)));
	cfg_build(f);
	gc_context* c = gc_ctx();
	for (u32 k = 0; k < 2; k++)
	{
		gpr[4] = 0xCAFE;
		set_cr(k ? 0x20000000 : 0);//cr0.eq
		u64 t0 = c->scyc;
		u32 ek = irint_run(*X, f);
		u32 want = k ? 0xCAFE : 0x12345678;
		CHECK(ek == EK_IND && pc == want && npc == want && gpr[3] == want);
		CHECK(gpr[5] == (k ? 0xFFFFFFF9 : want + 1) && xer.ca == k);
		CHECK(cr_get_field(1) == (k ? 0xA : 0x0) && c->scyc == t0);
	}
	CHECK(irint_val(*X, 7, 0) == 0x123456789Aull);
	//time : insn k of a guest block at start + k , a guest block head entered in the region checks for events
	static const char* two =
	"rgn @80003100 mtag=0x0000 props=0x2\n"
	"gi 0 @80003100 38630001 +0\n"
	"gi 1 @80003104 38630001 +0\n"
	"b0 @80003100 succ=b1,- fl=0x1\n"
	"  %0 = gblk aux=0x80003100 gi=0\n"
	"  %1 = interp aux=0x38630001 gi=0\n"
	"  %2 = br b1 gi=0\n"
	"b1 @80003104 succ=-,- fl=0x1\n"
	"  %3 = gblk aux=0x80003104 gi=1\n"
	"  %4 = interp aux=0x38630001 gi=1\n"
	"  %5 = exit #0 aux=0x80003108 gi=1\n";
	nfn_init(f, ar);
	CHECK(nir_parse(f, two, err, sizeof(err)));
	cfg_build(f);
	CHECK(nir_validate(f, err, sizeof(err)));
	for (u32 k = 0; k < 2; k++)
	{
		gpr[3] = 0;
		u64 t0 = c->scyc;
		c->snext = k ? t0 + 1 : t0 + 100;
		u32 ek = irint_run(*X, f);
		CHECK(ek == (k ? EK_EVENT : EK_FIXED) && pc == (k ? 0x80003104 : 0x80003108) && gpr[3] == (k ? 1 : 2) && c->scyc == t0 + (k ? 1 : 2));
	}
	gc_reset(0x80003100);
}

//---- --cpu irint vs the interpreter ----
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
	u32 ev_pc, ev_r3, ev_n, r3, r4, pc_end;
	u64 ev_cyc, cyc;
};
static run_res run_prog(cpu_if* core, const u32* code, u32 n, u64 at, bool exact)
{
	cpu_if* old = cpu;
	cpu = core;
	gc_reset(0x80003100);
	put_code(0x80003100, code, n);
	static const u32 vec[] = { 0x38630064, 0x38630064, I_B_SELF };//addi r3,r3,100 x2 ; b .
	put_code(0x80000700, vec, 3);
	gpr[3] = 0;
	ev_pc = ev_r3 = ev_n = 0;
	ev_cyc = 0;
	sched_add(sched_now() + at, ev_cb, 0);
	gc_set_exact_events(exact);
	gc_set_test_mode(true, 100000);
	cpu->run();
	gc_set_test_mode(false, 0);
	gc_set_halt_on_invalid(false);
	gc_set_exact_events(false);
	run_res r = { ev_pc, ev_r3, ev_n, gpr[3], gpr[4], pc, ev_cyc, sched_now() };
	cpu = old;
	gc_reset(0x80003100);
	return r;
}
static bool same(const run_res& a, const run_res& b)
{
	bool s = memcmp(&a, &b, sizeof(a)) == 0;
	if (!s)
		printf("  interp ev %08X r3 %u n %u cyc %llu , end r3 %u r4 %u pc %08X cyc %llu\n  irint  ev %08X r3 %u n %u cyc %llu , end r3 %u r4 %u pc %08X cyc %llu\n", a.ev_pc, a.ev_r3, a.ev_n, (unsigned long long)a.ev_cyc, a.r3, a.r4, a.pc_end, (unsigned long long)a.cyc, b.ev_pc, b.ev_r3, b.ev_n, (unsigned long long)b.ev_cyc, b.r3, b.r4, b.pc_end, (unsigned long long)b.cyc);
	return s;
}

static void t_cpu()
{
	cpu_if* ir = GetIrint();
	//w/ ngc_unit --cpu irint it is the running core already
	bool own = cpu != ir;
	CHECK(!own || ir->init());
	static u32 code[128];
	const jit_profile* profs[] = { &kIrint, &kIrintNoOpt, &kIrintInterp, &kIrintFull };
	for (u32 pi = 0; pi < 4; pi++)
	{
		irint_set_profile(profs[pi]);
		//straight line past the cap , an event mid way
		for (u32 i = 0; i < 100; i++)
			code[i] = I_ADDI_R3_1;
		code[100] = I_B_SELF;
		for (u32 ex = 0; ex < 2; ex++)
			for (u64 at = 1; at < 110; at += 9)
				CHECK(same(run_prog(GetInterpreter(), code, 101, at, ex), run_prog(ir, code, 101, at, ex)));
		//a loop : li r4,20 ; loop: addi r3,r3,1 ; addic. r4,r4,-1 ; bne loop ; tw (to 0x700) ; b .
		static const u32 loop[] = { 0x38800014, I_ADDI_R3_1, 0x3484FFFF, 0x4082FFF8, 0x7FE00008, I_B_SELF };
		for (u64 at = 1; at < 80; at += 3)
			CHECK(same(run_prog(GetInterpreter(), loop, 6, at, false), run_prog(ir, loop, 6, at, false)));
		//'b .' mid block in test mode
		static const u32 stopb[] = { I_ADDI_R3_1, I_ADDI_R3_1, I_B_SELF };
		CHECK(same(run_prog(GetInterpreter(), stopb, 3, 1, false), run_prog(ir, stopb, 3, 1, false)));
		CHECK(same(run_prog(GetInterpreter(), stopb, 3, 50, false), run_prog(ir, stopb, 3, 50, false)));
	}
	irint_set_profile(0);
	if (own)
		ir->term();
	//irint_term freed the core's state , the next init makes it again
}

static int t_nir()
{
	fails = 0;
	if (!ar)
		ar = nir_arena_new();
	if (!X)
		X = irx_new();
	lift_init();
	t_rows();
	t_form();
	t_text();
	t_valid();
	t_irint();
	t_cpu();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(nir, t_nir);
