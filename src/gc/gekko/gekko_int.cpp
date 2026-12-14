#include "gekko_int.h"
#include "regs.h"
#include "cpu_ops.h"
#include "cpu_ops_common.h"
#include "spr.h"
#include "exceptions.h"
#include "timer.h"

#include "gc/sched.h"
#include "gc/vi/vi.h"
#include "gc/mem/mem.h"

//core cycles per instruction , flat for now
#define CPU_CPI (1)
//longest run w/o returning to the loop (stop flag , max cycles , vi)
#define CPU_SLICE (2048)

std::atomic<bool> b_cpu_run(true);

//headless test mode
bool int_stop_on_self_branch = false;
u64 int_max_cycles = 0;

static u64 slice_ev;

u32 RotMask[32][32];
bool int_cpu_init()
{
	for (u32 mb = 0; mb < 32; mb++)
	{
		for (u32 me = 0; me < 32; me++)
		{
			u32 mask = ((u32)-1 >> mb) ^ ((me >= 31) ? 0 : ((u32)-1) >> (me + 1));
			RotMask[mb][me] = (mb > me) ? ~(mask) : (mask);
		}
	}

	ngc_log("cpu init");
	return true;
}

void int_cpu_term()
{
	ngc_log("cpu term");
}

//vi still counts cycles (phase 3 moves it to its own events)
static void slice_event(u32 param, u32 late)
{
	UpdateVI(CPU_SLICE + late);
	slice_ev = sched_in(CPU_SLICE, slice_event, 0);
}

void int_cpu_reset(u32 reset_vector)
{
	ngc_log("cpu reset");
	b_cpu_run = true;
	pc = reset_vector;
	npc = reset_vector;
	memset(gpr, 0, sizeof(gpr));
	memset(fpr, 0, sizeof(fpr));

	set_cr(0);
	set_xer(0);
	cnt = 0;
	fpscr_write(0);
	gc_ctx()->exc_pending = 0;
	gc_ctx()->resv_valid = 0;
	memset(gc_ctx()->sr, 0, sizeof(gc_ctx()->sr));

	//state the ipl leaves for a dol : translation on (bats) , fp on
	msr = MSR_FP | MSR_IR | MSR_DR | MSR_RI;

	//stack pointer (?)
	gpr[1] = 0x81600000;

	spr_reset();
	//the ipl/os leaves paired singles , psq and the gather pipe on
	HID2 = HID2_LSQE | HID2_WPE | HID2_PSE;
	timer_reset();

	sched_cancel(slice_ev);
	slice_ev = sched_in(CPU_SLICE, slice_event, 0);
}

void int_cpu_thread_init()
{
	ngc_log("cpu thread init");
}

void int_cpu_thread_term()
{
	ngc_log("cpu thread term");
}

//ends the current run , the loop services events/interrupts
void int_cpu_end_timeslice()
{
	sched_break();
}

void int_cpu_thread_run()
{
	ngc_log("cpu thread run");

	//main cpu loop
	do
	{
		//run up to the next event
		while (sched_cyc < sched_next)
		{
			//get opcode
			u32 op = g_fetch32(pc);

			//b . , used by the hw-tests to end
			if (op == 0x48000000 && int_stop_on_self_branch)
			{
				b_cpu_run = false;
				break;
			}

			//decode & execute handler , branches/exceptions set npc
			npc = pc + 4;
			cpu_op_table[gekko_decode(op)](op);
			pc = npc;

			sched_cyc += CPU_CPI;
		}

		sched_run_due();
		check_interrupts();

		if (int_max_cycles && sched_now() >= int_max_cycles)
			b_cpu_run = false;

		//still running ?
	}
	while (b_cpu_run);
}


cpu_if cpu_interpreter = {
	int_cpu_thread_init,
	int_cpu_thread_term,
	int_cpu_thread_run,
	int_cpu_init,
	int_cpu_term,
	int_cpu_reset,
	&b_cpu_run
};
