#include "cp.h"
#include "gc/gc_context.h"
#include "gc/mmio.h"

#define cp (gc_ctx()->cp)

void cp_fifo_written(u32 wptr)
{
}

bool cp_idle()
{
	return true;
}

static u16 cp_r16(u32 off)
{
	if (off >= CP_FIFO && off < CP_FIFO_END)
	{
		u32 v = cp.fifo[(off - CP_FIFO) >> 2];
		return (u16)((off & 2) ? (v >> 16) : v);
	}
	if (off >= CP_BBOX && off < CP_BBOX + 8)
		return cp.bbox[(off - CP_BBOX) >> 1];
	switch (off)
	{
	case CP_SR:
		return cp.sr | (cp_idle() ? CP_SR_RD_IDLE | CP_SR_CMD_IDLE : 0);
	case CP_CR:
		return cp.cr;
	case CP_CLEAR:
		return 0;
	case CP_PERF_SEL:
		return cp.perf_sel;
	case CP_TOKEN:
		return cp.token;
	}
	mmio_unknown(MMIO_CP, off, 2, false, 0);
	return 0;
}

static void cp_w16(u32 off, u16 v)
{
	if (off >= CP_FIFO && off < CP_FIFO_END)
	{
		u32* r = &cp.fifo[(off - CP_FIFO) >> 2];
		if (off & 2)
			*r = (*r & 0xFFFF) | ((u32)v << 16);
		else
			*r = (*r & 0xFFFF0000) | v;
		return;
	}
	if (off >= CP_BBOX && off < CP_BBOX + 8)
	{
		cp.bbox[(off - CP_BBOX) >> 1] = v;
		return;
	}
	switch (off)
	{
	case CP_SR:
		return;
	case CP_CR:
		cp.cr = v;
		return;
	case CP_CLEAR:
		cp.sr &= ~(v & (CP_SR_OVF | CP_SR_UNF));
		return;
	case CP_PERF_SEL:
		cp.perf_sel = v;
		return;
	case CP_TOKEN:
		cp.token = v;
		return;
	}
	mmio_unknown(MMIO_CP, off, 2, true, v);
}

u32 cp_read(u32 off, u32 sz)
{
	return mmio_rd16(off, sz, cp_r16);
}

void cp_write(u32 off, u32 v, u32 sz)
{
	mmio_wr16(off, v, sz, cp_r16, cp_w16);
}

bool cp_init()
{
	return true;
}

void cp_reset()
{
	memset(&cp, 0, sizeof(cp));
}

void cp_term()
{
}
