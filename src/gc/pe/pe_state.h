#pragma once
#include "types.h"

//pe state , in gc_context (gc_ctx()->pe)
//isr/token are __atomic (pe_raise_* , pe.cpp) , phase 4 raises them from the gx thread
//fin_req is counted up by the gx consumer (a draw done reached the pe) , the rest is the cpu thread's
struct pe_state
{
	u16 cfg[5];//0x00-0x08 : z config , alpha config , dst alpha , alpha mode , alpha read
	u16 isr;//0x0A , PE_ISR_*
	u16 token;//0x0E
	u32 fin_req;//draw dones done by the gx , __atomic
	u32 fin_seen;//fin_req at the last pe_sync
	u64 fin_due;//cycle the last one taken shows up
	u64 fin_ev;//its sched event , 0 none
};
