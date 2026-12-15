#include "mi.h"
#include "gc/gc_context.h"
#include "gc/mmio.h"

#define mi (gc_ctx()->mi)

static u16* mi_reg(u32 off)
{
	if (off < 0x10)
		return &mi.prot[off >> 1];
	if (off >= 0x30 && off < 0x30 + sizeof(mi.misc))
		return &mi.misc[(off - 0x30) >> 1];
	switch (off)
	{
	case 0x10:
		return &mi.prot_type;
	case 0x1C:
		return &mi.irq_mask;
	case 0x1E:
		return &mi.irq_cause;
	case 0x20:
		return &mi.unk_20;
	case 0x22:
		return &mi.fault_addr[0];
	case 0x24:
		return &mi.fault_addr[1];
	case MI_MEM_CFG:
		return &mi.mem_cfg;
	}
	return 0;
}

static u16 mi_r16(u32 off)
{
	u16* r = mi_reg(off);
	if (r)
		return *r;
	mmio_unknown(MMIO_MI, off, 2, false, 0);
	return 0;
}

static void mi_w16(u32 off, u16 v)
{
	u16* r = mi_reg(off);
	if (!r)
	{
		mmio_unknown(MMIO_MI, off, 2, true, v);
		return;
	}
	//cause bits are acked by writing them
	if (off == 0x1E)
		v = mi.irq_cause & ~v;
	*r = v;
}

u32 mi_read(u32 off, u32 sz)
{
	return mmio_rd16(off, sz, mi_r16);
}

void mi_write(u32 off, u32 v, u32 sz)
{
	mmio_wr16(off, v, sz, mi_r16, mi_w16);
}

bool mi_init()
{
	return true;
}

void mi_reset()
{
	memset(&mi, 0, sizeof(mi));
	mi.mem_cfg = MI_MEM_24MB;
}

void mi_term()
{
}
