//phase 2 cpu infrastructure : scheduler , tb/dec , exceptions , fp load/store conversions , fpr layout
#include "unit.h"
#include "gc/gc.h"
#include "gc/sched.h"
#include "gc/gekko/cpu_ops_common.h"
#include "gc/gekko/timer.h"
#include "gc/gekko/cpu_ops.h"
#include "gc/gekko/cpu_ops_ls.h"
#include "gc/mem/gpipe.h"
#include <cmath>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

static u32 ev_log[16];
static u32 ev_cnt;
static void ev_rec(u32 param, u32 late)
{
	if (ev_cnt < 16)
		ev_log[ev_cnt++] = param;
}
static u64 ev_self_id;
static void ev_self(u32 param, u32 late)
{
	ev_rec(param, late);
	if (param < 3)
		ev_self_id = sched_in(10, ev_self, param + 1);
}

static void t_sched()
{
	sched_reset();
	ev_cnt = 0;
	CHECK(sched_next == ~(u64)0);
	u64 a = sched_add(300, ev_rec, 3);
	u64 b = sched_add(100, ev_rec, 1);
	u64 c = sched_add(200, ev_rec, 2);
	CHECK(a && b && c && a != b && b != c);
	CHECK(sched_next == 100);
	CHECK(sched_cancel(c));
	CHECK(!sched_cancel(c));
	CHECK(!sched_pending(c) && sched_pending(a));
	sched_cyc = 99;
	sched_run_due();
	CHECK(ev_cnt == 0 && sched_next == 100);
	sched_cyc = 1000;
	sched_run_due();
	CHECK(ev_cnt == 2 && ev_log[0] == 1 && ev_log[1] == 3);
	CHECK(sched_next == ~(u64)0);
	CHECK(!sched_pending(a));

	//a callback re adding itself , only the due ones run
	ev_cnt = 0;
	sched_add(1000, ev_self, 0);
	sched_run_due();
	CHECK(ev_cnt == 1 && sched_next == 1010);
	sched_cyc = 1025;
	sched_run_due();
	//re added relative to now (1025)
	CHECK(ev_cnt == 2 && ev_log[1] == 1);
	CHECK(sched_next == 1035);
	sched_break();
	CHECK(sched_next == sched_cyc);
	sched_run_due();
	CHECK(sched_next == 1035);
	CHECK(sched_cancel(ev_self_id));

	//same cycle ties run in add order , not slot order
	sched_reset();
	ev_cnt = 0;
	u64 ia = sched_add(100, ev_rec, 9);//slot 0
	sched_add(50, ev_rec, 1);//slot 1
	CHECK(sched_cancel(ia));
	u64 ib = sched_add(50, ev_rec, 2);//slot 0 again
	CHECK(ib != ia && !sched_pending(ia) && sched_pending(ib));
	sched_cyc = 50;
	sched_run_due();
	CHECK(ev_cnt == 2 && ev_log[0] == 1 && ev_log[1] == 2);
	//a stale id stays stale across reset
	sched_reset();
	CHECK(sched_add(10, ev_rec, 0) != ib && !sched_pending(ib));
	sched_reset();
}

static void t_timer()
{
	gc_reset(0x80003100);
	CHECK(tb_read() == 0);
	CHECK(dec_read() == 0xFFF00000);
	sched_cyc = 12 * 1000 + 5;
	CHECK(tb_read() == 1000);
	CHECK(dec_read() == 0xFFF00000 - 1000);
	tb_write_u(0x12345678);
	CHECK(tb_read() == 0x12345678000003E8ull);
	tb_write_l(0xFFFFFFFF);
	CHECK(tb_read() == 0x12345678FFFFFFFFull);
	sched_cyc += 12;
	CHECK(tb_read() == 0x1234567900000000ull);

	//dec 0 -> -1 raises the request , ee off keeps it pending
	msr &= ~MSR_EE;
	gc_ctx()->exc_pending = 0;
	dec_write(10);
	CHECK(gc_ctx()->exc_pending == 0);
	u64 t0 = sched_cyc / 12;
	CHECK(sched_next <= (t0 + 11) * 12);
	sched_cyc = (t0 + 10) * 12;
	sched_run_due();
	CHECK(dec_read() == 0 && gc_ctx()->exc_pending == 0);
	sched_cyc = (t0 + 11) * 12;
	sched_run_due();
	CHECK(dec_read() == 0xFFFFFFFF && (gc_ctx()->exc_pending & EXC_PEND_DEC));
	//next transition is 2^32 ticks later
	gc_ctx()->exc_pending = 0;
	sched_cyc = (t0 + 5000) * 12;
	sched_run_due();
	CHECK(dec_read() == 0xFFFFFFFF - 4989 && gc_ctx()->exc_pending == 0);
	//msb 0 -> 1 by a write
	gc_ctx()->exc_pending = 0;
	dec_write(5);
	dec_write(0x80000000);
	CHECK(gc_ctx()->exc_pending & EXC_PEND_DEC);
	gc_ctx()->exc_pending = 0;
	dec_write(0x80000001);
	CHECK(gc_ctx()->exc_pending == 0);
}

static void t_exceptions()
{
	gc_reset(0x80003100);
	//sync , srr0 = pc , srr1 = msr bits + reason , msr cleared except me/ip/ile
	pc = 0x80001234;
	msr = MSR_EE | MSR_PR | MSR_FP | MSR_ME | MSR_IR | MSR_DR | MSR_RI | MSR_POW;
	exc_program(SRR1_PROG_TRAP);
	CHECK(SRR0 == 0x80001234);
	CHECK(SRR1 == ((MSR_EE | MSR_PR | MSR_FP | MSR_ME | MSR_IR | MSR_DR | MSR_RI) | SRR1_PROG_TRAP));
	CHECK(msr == MSR_ME);
	CHECK(npc == 0x700);

	//ip prefix , ile -> le
	msr = MSR_IP | MSR_ILE | MSR_FP;
	exc_sc();
	CHECK(SRR0 == 0x80001238 && npc == 0xFFF00C00);
	CHECK(msr == (MSR_IP | MSR_ILE | MSR_LE));

	//fp unavailable
	msr = MSR_IR | MSR_DR;
	CHECK(fp_check());
	CHECK(npc == 0x800 && SRR0 == 0x80001234);
	msr = MSR_FP;
	npc = 0;
	CHECK(!fp_check() && npc == 0);

	//rfi restores the saved bits , pc from srr0
	SRR0 = 0x80005003;
	SRR1 = MSR_EE | MSR_FP | MSR_IR | MSR_DR | SRR1_PROG_ILL;
	msr = MSR_ME;
	exc_rfi();
	CHECK(npc == 0x80005000);
	CHECK(msr == (MSR_EE | MSR_FP | MSR_IR | MSR_DR));
	CHECK(sched_next == sched_cyc);//ee 0 -> 1 , re check

	//async dec , only w/ ee
	gc_ctx()->exc_pending = EXC_PEND_DEC;
	pc = 0x80000400;
	msr = MSR_FP;
	CHECK(!check_interrupts());
	msr = MSR_FP | MSR_EE;
	CHECK(check_interrupts());
	CHECK(pc == 0x900 && npc == 0x900 && SRR0 == 0x80000400);
	CHECK(SRR1 == (MSR_FP | MSR_EE) && msr == 0);
	CHECK(gc_ctx()->exc_pending == 0);
	msr = MSR_EE;
	CHECK(!check_interrupts());

	//the external line going up breaks the run , only w/ ee
	sched_next = ~(u64)0;
	msr = 0;
	ext_irq_changed();
	CHECK(sched_next == ~(u64)0);
	msr = MSR_EE;
	ext_irq_changed();
	CHECK(sched_next == sched_cyc);

	//fe0|fe1 enabled w/ fpscr[fex] set -> fp enabled program exception , srr0 = the next instruction
	fpscr_write(FPSCR_ZE | FPSCR_ZX);
	CHECK(fpscr & FPSCR_FEX);
	pc = 0x80001000;
	npc = 0x80001004;
	msr = MSR_FP | MSR_ME;
	msr_write(MSR_FP | MSR_ME | MSR_FE0);
	CHECK(npc == 0x700 && SRR0 == 0x80001004);
	CHECK(SRR1 == (MSR_FP | MSR_ME | MSR_FE0 | SRR1_PROG_FPE | SRR1_PROG_NEXT));
	CHECK(msr == MSR_ME);
	//rfi into fe1 , srr0 = the rfi target
	SRR0 = 0x80002000;
	SRR1 = MSR_FP | MSR_FE1;
	msr = MSR_ME;
	exc_rfi();
	CHECK(npc == 0x700 && SRR0 == 0x80002000 && (SRR1 & SRR1_PROG_FPE));
	//already enabled , or fex clear : nothing
	msr = MSR_FE0;
	npc = 0x80001004;
	msr_write(MSR_FE0 | MSR_FE1);
	CHECK(npc == 0x80001004);
	fpscr_write(0);
	msr = 0;
	msr_write(MSR_FE0);
	CHECK(npc == 0x80001004 && msr == MSR_FE0);
	msr = 0;
}

//op encodings , x form (31)
static u32 op_x(u32 xo, u32 rt, u32 ra_, u32 rb_, u32 rc)
{
	return 31u << 26 | rt << 21 | ra_ << 16 | rb_ << 11 | xo << 1 | rc;
}

static void t_ls()
{
	gc_reset(0x80003100);
	//the reservation is on the physical granule , ram mirrors match
	g_w32(0x1000, 0x11111111);
	gpr[3] = 0x80001000;
	gpr[4] = 0xC0001004;
	gpr[5] = 0x22222222;
	gpr[6] = 0;
	cpu_opcode_lwarx(op_x(20, 7, 0, 3, 0));
	CHECK(gpr[7] == 0x11111111);
	cpu_opcode_stwcx_dot(op_x(150, 5, 0, 4, 1));
	CHECK(cr_get_field(0) == 2 && g_r32(0x1004) == 0x22222222);
	//no reservation now
	cpu_opcode_stwcx_dot(op_x(150, 6, 0, 4, 1));
	CHECK(cr_get_field(0) == 0 && g_r32(0x1004) == 0x22222222);

	//dcbz_l outside the 0xE0000000 window leaves ram alone
	HID2 |= HID2_LCE;
	g_w32(0x1000, 0x33333333);
	cpu_opcode_dcbz_l(0x100007EC | 3 << 11);
	CHECK(g_r32(0x1000) == 0x33333333);
	HID2 &= ~HID2_LCE;

	//gather pipe : a partial burst never sets bne (libogc spins on bne=0 w/ one left)
	gp_reset();
	wpar_write(GP_ADDR);
	HID2 &= ~HID2_WPE;
	WriteMem32(0xCC008000, 0x12345678);
	CHECK(gc_ctx()->gp_fill == 4 && wpar_read() == GP_ADDR);
	//ungathered , the pi's bytes stay over a wpar write
	wpar_write(GP_ADDR);
	CHECK(gc_ctx()->gp_fill == 4);
	HID2 |= HID2_WPE;
	CHECK(wpar_read() == GP_ADDR);
	WriteMem32(0xCC008000, 0x12345678);
	CHECK(gc_ctx()->gp_fill == 8 && wpar_read() == GP_ADDR);
	//gathered , a wpar write drops the partial burst
	wpar_write(0x0C000000);
	CHECK(gc_ctx()->gp_fill == 0 && wpar_read() == 0x0C000000);
	//wpar elsewhere : not gathered
	WriteMem32(0xCC008000, 0x12345678);
	CHECK(gc_ctx()->gp_fill == 4 && wpar_read() == 0x0C000000);
	wpar_write(GP_ADDR);
	gp_reset();
}

static void t_fpconv()
{
	//load single
	CHECK(f32_to_f64_bits(0x3F800000) == 0x3FF0000000000000ull);
	CHECK(f32_to_f64_bits(0xC0490FDB) == f64_bits((f64)bits_f32(0xC0490FDB)));
	CHECK(f32_to_f64_bits(0x80000000) == 0x8000000000000000ull);
	CHECK(f32_to_f64_bits(0x7F800000) == 0x7FF0000000000000ull);
	CHECK(f32_to_f64_bits(0x7F800001) == 0x7FF0000020000000ull);//snan stays snan
	CHECK(f32_to_f64_bits(0xFFC00000) == 0xFFF8000000000000ull);
	CHECK(f32_to_f64(0x00000001) == ldexp(1.0, -149));
	CHECK(f32_to_f64(0x807FFFFF) == -ldexp((f64)0x7FFFFF, -149));
	//store single
	CHECK(f64_bits_to_f32(0x3FF0000000000000ull) == 0x3F800000);
	CHECK(f64_bits_to_f32(0x7FF0000020000000ull) == 0x7F800001);
	CHECK(f64_bits_to_f32(0x8000000000000000ull) == 0x80000000);
	CHECK(f64_to_f32_bits(ldexp(1.0, -149)) == 0x00000001);
	CHECK(f64_to_f32_bits(-ldexp(1.0, -127)) == 0x80400000);
	CHECK(f64_to_f32_bits(ldexp(3.0, -150)) == 0x00000001);//truncates
	CHECK(f64_to_f32_bits(1.0 + ldexp(1.0, -30)) == 0x3F800000);//no rounding
	for (u32 w = 0x00000001; w < 0x7F800000; w = w * 3 + 7)
		CHECK(f64_bits_to_f32(f32_to_f64_bits(w)) == w);
	CHECK(ps_round_single(1.0 + ldexp(1.0, -30)) == 1.0);
}

static void t_fpr_layout()
{
	//ps0 is the guest word at a , ps1 at a+4 , so the pair sits like ram does
	fpr[3].ps0 = 1.0;
	fpr[3].ps1 = 2.0;
	u8* p0 = (u8*)&fpr[3].ps0;
	u8* p1 = (u8*)&fpr[3].ps1;
#if HOST_BIG_ENDIAN
	CHECK(p0 < p1);
#else
	CHECK(p0 > p1);
#endif
	CHECK(sizeof(fpr[0]) == 16);
	fpr_set_ps0_bits(3, 0x400921FB54442D18ull);
	CHECK(fpr[3].ps0 == 3.141592653589793 && fpr[3].ps1 == 2.0);
	CHECK(fpr_ps1_bits(3) == 0x4000000000000000ull);

	//fpscr helpers
	fpscr = 0;
	fpscr_raise(FPSCR_VXSNAN);
	CHECK(fpscr == (FPSCR_FX | FPSCR_VX | FPSCR_VXSNAN));
	fpscr = FPSCR_VE;
	fpscr_raise(FPSCR_VXZDZ);
	CHECK(fpscr == (FPSCR_FX | FPSCR_FEX | FPSCR_VX | FPSCR_VXZDZ | FPSCR_VE));
	cr_cr1();
	CHECK(cr_get_field(1) == 0xE);
	fpscr_write(0);
	CHECK(fp_fprf(-0.0) == 0x12 && fp_fprf(1.0) == 0x4 && fp_fprf(-ldexp(1.0, -1074)) == 0x18);
	CHECK(fp_cmp_cc(1.0, 2.0) == 8 && fp_cmp_cc(bits_f64(0x7FF8000000000000ull), 1.0) == 1);
}

static int cpu_core_tests()
{
	fails = 0;
	t_sched();
	t_timer();
	t_exceptions();
	t_ls();
	t_fpconv();
	t_fpr_layout();
	//leave a clean state for later tests
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(cpu_core, cpu_core_tests);
