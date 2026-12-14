#include "cp.h"
#include "gc/gc_context.h"
#include "gc/mmio.h"
#include "gc/gx/gx.h"

#define cp (gc_ctx()->cp)

static u16 cp_r16(u32 off)
{
	//a read is a sync point (threaded : waits for the consumer)
	gx_poll();
	if (off >= CP_FIFO && off < CP_FIFO_END)
	{
		u32 i = (off - CP_FIFO) >> 2;
		u32 v = cp.fifo[i];
		if (i == CP_F_WPTR)
			v = gx_cp_wptr();
		else if (i == CP_F_RPTR)
			v = gx_cp_rptr();
		else if (i == CP_F_DIST)
			v = gx_cp_dist();
		return (u16)((off & 2) ? (v >> 16) : v);
	}
	if (off >= CP_BBOX && off < CP_BBOX + 8)
		return cp.bbox[(off - CP_BBOX) >> 1];
	switch (off)
	{
	case CP_SR:
		return gx_cp_sr();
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
	//the live pointers / status after everything already sent , like inline
	gx_poll();
	if (off >= CP_FIFO && off < CP_FIFO_END)
	{
		u32 i = (off - CP_FIFO) >> 2;
		//the live pointers as the base of the merge
		u32 cur = cp.fifo[i];
		if (i == CP_F_WPTR)
			cur = gx_cp_wptr();
		else if (i == CP_F_RPTR)
			cur = gx_cp_rptr();
		else if (i == CP_F_DIST)
			cur = gx_cp_dist();
		if (off & 2)
			cur = (cur & 0xFFFF) | ((u32)v << 16);
		else
			cur = (cur & 0xFFFF0000) | v;
		gx_park();
		cp.fifo[i] = cur;
		gx_cfg_changed((i == CP_F_WPTR || i == CP_F_RPTR || i == CP_F_DIST) ? i : ~0u);
		gx_unpark();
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
		gx_park();
		cp.cr = v;
		gx_cfg_changed(~0u);
		gx_unpark();
		return;
	case CP_CLEAR:
		gx_cp_clear(v);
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
