#pragma once
#include "types.h"

//pi state , in gc_context (gc_ctx()->pi)
//intsr is only touched w/ __atomic ops (pi_irq_* , pi.cpp) , a second thread may set bits
struct pi_state
{
	u32 intsr;//cause bits , PI_INT_* (rswst is not stored , see rsw_pressed)
	u32 intmr;//mask
	u32 fifo_base;//0x0C , cpu fifo (gather pipe target)
	u32 fifo_end;//0x10 , last 32 byte slot
	u32 fifo_wptr;//0x14 , PI_FIFO_WRAP set when the pipe wrapped to base
	u32 fifo_reset;//0x18
	u32 reset;//0x24 , PI_RESET_*
	u32 rsw_pressed;//reset switch held (rswst reads 0)
};
