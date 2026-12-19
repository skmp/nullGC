//pi interrupt core : intsr/intmr , ack , rswst , ext exception delivery , raise from a second thread ,
//cp/pe regs , mmio warn once
#include "unit.h"
#include "gc/gc.h"
#include "gc/sched.h"
#include "gc/pi/pi.h"
#include "gc/pe/pe.h"
#include "gc/cp/cp.h"
#include "gc/di/di.h"
#include "gc/gc_context.h"
#include "gc/gekko/cpu_ops_common.h"
#include "gc/mem/mem.h"
#include "platform/plat.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define INTSR 0xCC003000
#define INTMR 0xCC003004

static void t_regs()
{
	gc_reset(0x80003100);
	//nothing pending , reset switch not pressed
	CHECK(ReadMem32(INTSR) == PI_RSWST);
	CHECK(ReadMem32(INTMR) == 0);
	WriteMem32(INTMR, 0xFFFFFFFF);
	CHECK(ReadMem32(INTMR) == PI_INT_MASK);
	WriteMem32(INTMR, 0);
	//device bits are levels , writes don't clear them , the pi latched ones are w1c
	pi_irq_raise(PI_INT_VI | PI_INT_RSW);
	CHECK(ReadMem32(INTSR) == (PI_RSWST | PI_INT_VI | PI_INT_RSW));
	WriteMem32(INTSR, 0xFFFFFFFF);
	CHECK(ReadMem32(INTSR) == (PI_RSWST | PI_INT_VI));
	pi_irq_lower(PI_INT_VI);
	CHECK(ReadMem32(INTSR) == PI_RSWST);
	pi_reset_switch(true);
	CHECK(ReadMem32(INTSR) == PI_INT_RSW);
	pi_reset_switch(false);
	WriteMem32(INTSR, PI_INT_RSW);
	CHECK(ReadMem32(INTSR) == PI_RSWST);
	CHECK(ReadMem32(0xCC00302C) == PI_REVISION_VALUE);
	CHECK(ReadMem32(0xCC003024) == PI_RESET_INIT);
	//fifo wptr keeps the wrap bit
	WriteMem32(0xCC003014, 0x04001020);
	CHECK(ReadMem32(0xCC003014) == 0x04001020);
}

static void t_delivery()
{
	gc_reset(0x80003100);
	//ee off : pending , not taken
	msr = MSR_ME | MSR_IR | MSR_DR;
	pc = 0x80004000;
	WriteMem32(INTMR, PI_INT_DI);
	pi_irq_raise(PI_INT_DI);
	CHECK(ext_irq_pending() != 0);
	CHECK(!check_interrupts());
	//masked source : no line
	WriteMem32(INTMR, PI_INT_SI);
	CHECK(ext_irq_pending() == 0);
	WriteMem32(INTMR, PI_INT_DI | PI_INT_SI);
	//ee on : the line breaks the slice and is taken , srr0 = next instruction , srr1 = old msr
	sched_next = ~0ull;
	msr_write(msr | MSR_EE);
	CHECK(sched_next == sched_cyc);
	CHECK(check_interrupts());
	CHECK(pc == 0x500 && SRR0 == 0x80004000 && (SRR1 & MSR_EE) && !(msr & MSR_EE));
	//raise while ee is on stops the run
	pi_irq_lower(PI_INT_DI);
	msr |= MSR_EE;
	sched_next = ~0ull;
	pi_irq_raise(PI_INT_SI);
	CHECK(sched_next == sched_cyc);
	pi_irq_lower(PI_INT_SI);
	CHECK(!check_interrupts());
	msr = 0;
}

//second producer , like the phase 4 gx thread
static u32 thr_raise(void* p)
{
	pi_irq_thread_async();
	for (u32 i = 0; i < 20000; i++)
	{
		pi_irq_raise(PI_INT_PE_TOKEN);
		pi_irq_lower(PI_INT_PE_TOKEN);
	}
	pi_irq_raise(PI_INT_PE_FINISH);
	return 0;
}

static void t_two_threads()
{
	gc_reset(0x80003100);
	msr = 0;
	u64 sn = sched_next;
	plat_thread* t = plat_thread_create(thr_raise, 0);
	CHECK(t != 0);
	//the cpu thread toggles its own bit meanwhile , none of the bits may be lost
	for (u32 i = 0; i < 20000; i++)
	{
		pi_irq_raise(PI_INT_VI);
		CHECK((ReadMem32(INTSR) & PI_INT_VI) != 0);
		pi_irq_lower(PI_INT_VI);
	}
	pi_irq_raise(PI_INT_AI);
	if (t)
		plat_thread_join(t);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == (PI_INT_AI | PI_INT_PE_FINISH));
	//the async side never touched the scheduler
	CHECK(sched_next == sn);
	WriteMem32(INTMR, PI_INT_PE_FINISH);
	CHECK(pi_irq_active() == PI_INT_PE_FINISH);
}

static void t_cp_pe()
{
	gc_reset(0x80003100);
	//cp sr : idle , fifo regs read back
	CHECK((ReadMem16(0xCC000000) & 0xC) == 0xC);
	WriteMem16(0xCC000034, 0x1240);
	WriteMem16(0xCC000036, 0x0012);
	CHECK(ReadMem16(0xCC000034) == 0x1240 && ReadMem16(0xCC000036) == 0x0012);
	//pe token/finish : status + enable -> pi , acked by writing 1
	WriteMem16(0xCC00100A, PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN);
	pe_set_token(0x1234);
	pe_raise_token();
	CHECK(ReadMem16(0xCC00100E) == 0x1234);
	//the status bits read 0
	CHECK(ReadMem16(0xCC00100A) == (PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN));
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == PI_INT_PE_TOKEN);
	pe_raise_finish();
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == (PI_INT_PE_TOKEN | PI_INT_PE_FINISH));
	WriteMem16(0xCC00100A, PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN | PE_ISR_TOKEN);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == PI_INT_PE_FINISH);
	//disabling drops the line , it stays pending
	WriteMem16(0xCC00100A, 0);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == 0);
	CHECK(ReadMem16(0xCC00100A) == 0);
	WriteMem16(0xCC00100A, PE_ISR_FINISH_EN);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == PI_INT_PE_FINISH);
	//an ack of the other one , as a read modify write
	pe_raise_token();
	WriteMem16(0xCC00100A, ReadMem16(0xCC00100A) | PE_ISR_TOKEN_EN | PE_ISR_TOKEN);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == PI_INT_PE_FINISH);
	WriteMem16(0xCC00100A, PE_ISR_FINISH);
	WriteMem16(0xCC00100A, PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == 0);
}

//8/16 bit writes to the other lane of a register w/ write 1 to clear bits don't ack them
static void t_narrow()
{
	gc_reset(0x80003100);
	pi_irq_raise(PI_INT_ERR | PI_INT_RSW);
	WriteMem16(INTSR, 0);
	WriteMem8(INTSR + 1, 0);
	CHECK(ReadMem32(INTSR) == (PI_RSWST | PI_INT_ERR | PI_INT_RSW));
	WriteMem8(INTSR + 3, PI_INT_ERR);
	CHECK(ReadMem32(INTSR) == (PI_RSWST | PI_INT_RSW));
	WriteMem32(INTSR, PI_INT_RSW);
	pe_raise_finish();
	WriteMem8(0xCC00100A, 0);
	WriteMem16(0xCC00100A, PE_ISR_FINISH_EN);
	CHECK((ReadMem32(INTSR) & PI_INT_MASK) == PI_INT_PE_FINISH);
	WriteMem16(0xCC00100A, PE_ISR_FINISH);
	gc_ctx()->di.sr |= DI_SR_TCINT;
	gc_ctx()->di.cvr |= DI_CVR_INT;
	WriteMem16(0xCC006000, 0);
	WriteMem16(0xCC006004, 0);
	CHECK((ReadMem32(0xCC006000) & DI_SR_TCINT) && (ReadMem32(0xCC006004) & DI_CVR_INT));
	WriteMem8(0xCC006003, DI_SR_TCINT);
	WriteMem8(0xCC006007, DI_CVR_INT);
	CHECK(!(ReadMem32(0xCC006000) & DI_SR_TCINT) && !(ReadMem32(0xCC006004) & DI_CVR_INT));
}

//efb peek/poke answers (the gx backend) , no bus error , an empty area latches one
static void t_bus_error()
{
	gc_reset(0x80003100);
	WriteMem32(0xC8001004, 0x00345678);
	CHECK(ReadMem32(0xC8001004) == 0x00345678 && ReadMem16(0x083FF000) == 0);
	CHECK(!(ReadMem32(INTSR) & PI_INT_ERR));
	ReadMem32(0xD0000000);
	CHECK(ReadMem32(INTSR) & PI_INT_ERR);
	WriteMem32(INTSR, PI_INT_ERR);
}

static int pi_irq_tests()
{
	fails = 0;
	t_regs();
	t_delivery();
	t_two_threads();
	t_cp_pe();
	t_narrow();
	t_bus_error();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(pi_irq, pi_irq_tests);
