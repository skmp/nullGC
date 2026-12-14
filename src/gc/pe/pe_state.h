#pragma once
#include "types.h"

//pe state , in gc_context (gc_ctx()->pe)
//isr/token are __atomic (pe_raise_* , pe.cpp) , phase 4 raises them from the gx thread
struct pe_state
{
	u16 cfg[5];//0x00-0x08 : z config , alpha config , dst alpha , alpha mode , alpha read
	u16 isr;//0x0A , PE_ISR_*
	u16 token;//0x0E
};
