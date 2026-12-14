//ai : AISCNT rate (computed from the clock) , play/stop , SCRESET , AIIT match -> AIINT -> pi ,
//AIINTVLD hold , w1c , rate bits
#include "unit.h"
#include "gc/gc.h"
#include "gc/sched.h"
#include "gc/pi/pi.h"
#include "gc/ai/ai.h"
#include "gc/mem/mem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define AIR(o) (0xCC006C00 + (o))

static void run(u64 n)
{
	u64 t = sched_now() + n;
	while (sched_next <= t)
	{
		if (sched_next > sched_cyc)
			sched_cyc = sched_next;
		sched_run_due();
	}
	sched_cyc = t;
	sched_run_due();
}

static u32 cnt()
{
	return ReadMem32(AIR(AI_SCNT));
}

static void t_counter()
{
	gc_reset(0x80003100);
	CHECK(ReadMem32(AIR(AI_CR)) == 0);
	CHECK(ai_dma_rate() == 48000 && ai_stream_rate() == 32000);
	//stopped : no count
	run(1000000);
	CHECK(cnt() == 0);
	//48 khz : 10125 cycles a sample
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR | AI_CR_SCRESET);
	CHECK(ReadMem32(AIR(AI_CR)) == (AI_CR_PSTAT | AI_CR_AISFR));
	run(10125 * 100 - 1);
	CHECK(cnt() == 99);
	run(1);
	CHECK(cnt() == 100);
	//other cr writes keep the phase
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR | AI_CR_AIINTMSK);
	run(10125 * 100);
	CHECK(cnt() == 200);
	//writes to the counter are ignored
	WriteMem32(AIR(AI_SCNT), 5);
	CHECK(cnt() == 200);
	//stop holds it
	WriteMem32(AIR(AI_CR), AI_CR_AISFR);
	run(10125 * 100);
	CHECK(cnt() == 200);
	//32 khz : 15187.5 cycles a sample
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_SCRESET);
	CHECK(cnt() == 0);
	CHECK(ai_stream_rate() == 32000);
	run(30375 - 1);
	CHECK(cnt() == 1);
	run(1);
	CHECK(cnt() == 2);
	run(15187 * 1000);
	CHECK(cnt() == 1001 || cnt() == 1002);
	//volume
	WriteMem32(AIR(AI_VR), 0x12345678);
	CHECK(ReadMem32(AIR(AI_VR)) == 0x5678);
	WriteMem32(AIR(AI_CR), AI_CR_AFR);
	CHECK(ai_dma_rate() == 32000);
}

static void t_aiit()
{
	gc_reset(0x80003100);
	WriteMem32(0xCC003004, PI_INT_AI);
	WriteMem32(AIR(AI_IT), 50);
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR | AI_CR_SCRESET | AI_CR_AIINTMSK);
	run(10125 * 50 - 1);
	CHECK(!(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT));
	CHECK(pi_irq_active() == 0);
	run(1);
	CHECK(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT);
	CHECK(pi_irq_active() == PI_INT_AI);
	//narrow write elsewhere does not ack it
	WriteMem8(AIR(AI_CR + 2), 0);
	CHECK(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT);
	//w1c
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR | AI_CR_AIINTMSK | AI_CR_AIINT);
	CHECK(!(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT));
	CHECK(pi_irq_active() == 0);
	//the match is a step onto AIIT : setting AIIT to the current count does nothing until it wraps
	WriteMem32(AIR(AI_IT), cnt());
	run(10125 * 10);
	CHECK(!(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT));
	//masked : status , no line
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR);
	WriteMem32(AIR(AI_IT), cnt() + 3);
	run(10125 * 4);
	CHECK(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT);
	CHECK(pi_irq_active() == 0);
	//AIINTVLD : AIINT holds , matches are ignored
	WriteMem32(AIR(AI_CR), AI_CR_PSTAT | AI_CR_AISFR | AI_CR_AIINT | AI_CR_AIINTVLD | AI_CR_AIINTMSK);
	WriteMem32(AIR(AI_IT), cnt() + 3);
	run(10125 * 4);
	CHECK(!(ReadMem32(AIR(AI_CR)) & AI_CR_AIINT));
	WriteMem32(0xCC003004, 0);
}

static int ai_tests()
{
	fails = 0;
	t_counter();
	t_aiit();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(ai, ai_tests);
