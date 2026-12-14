#pragma once
#include "types.h"
#include "gc/sched.h"

//time base and decrementer , both tick at core/12 (bus/4 , 40.5 mhz)
//kept as an offset from the scheduler clock , nothing ticks per instruction
#define TB_DIV 12

static INLINE u64 tb_ticks()
{
	return sched_now() / TB_DIV;
}
//64 bit tb , tbl/tbu are its halves
u64 tb_read();
void tb_write(u64 v);
void tb_write_l(u32 v);//mtspr 284
void tb_write_u(u32 v);//mtspr 285

//dec counts down , the 0 -> -1 transition (msb 0 -> 1) requests a decrementer exception
u32 dec_read();
//mtspr 22 , a write that sets the msb from 0 to 1 requests one too
void dec_write(u32 v);

//cpu reset , tb = 0 , dec = 0xFFF00000 , cancels/reschedules the dec event
void timer_reset();
