#pragma once
#include "types.h"

//mi state , in gc_context (gc_ctx()->mi)
struct mi_state
{
	u16 prot[8];//0x00-0x0E , 4 protected regions , start/end pairs (1k units)
	u16 prot_type;//0x10 , 2 bits per region
	u16 irq_mask;//0x1C
	u16 irq_cause;//0x1E
	u16 unk_20;//0x20
	u16 fault_addr[2];//0x22/0x24 , address of the last violation
	u16 mem_cfg;//0x28 , memory size config
	u16 misc[0x30];//0x30-0x8E , counters and the rest , stored only
};
