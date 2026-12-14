#pragma once
#include "types.h"

//cp state , in gc_context (gc_ctx()->cp)
//phase 3 : register storage only , no command processing (the gx consumer is phase 4)
//the 32 bit fifo regs are lo half at the lower offset , hi at +2
struct cp_state
{
	u16 sr;//0x00 , stored overflow/underflow/bp bits , idle bits are added on read
	u16 cr;//0x02
	u16 perf_sel;//0x06
	u16 token;//0x0E
	u16 bbox[4];//0x10-0x16
	u32 fifo[8];//0x20-0x3E : base end hiwm lowm rwdist wptr rptr bp
};
