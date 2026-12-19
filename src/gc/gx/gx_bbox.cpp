//pe bounding box : the bp writes and pe reads , the backends count the pixels (gx_bbox.h has the rule)
#include "gx_bbox.h"
#include "gx.h"
#include "gx_cp.h"
#include "gx_regs.h"
#include "backend.h"

static INLINE void amin(u32* p, u32 v)
{
	u32 o = __atomic_load_n(p, __ATOMIC_RELAXED);
	while (v < o && !__atomic_compare_exchange_n(p, &o, v, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static INLINE void amax(u32* p, u32 v)
{
	u32 o = __atomic_load_n(p, __ATOMIC_RELAXED);
	while (v > o && !__atomic_compare_exchange_n(p, &o, v, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

void gx_bbox_merge(u32 box[4], const gx_bb_acc* a)
{
	if (a->empty())
		return;
	amin(&box[0], (u32)a->l);
	amax(&box[1], (u32)a->r);
	amin(&box[2], (u32)a->t);
	amax(&box[3], (u32)a->b);
}

void gx_bbox_out(const u32 box[4], u16 v[4])
{
	for (u32 i = 0; i < 4; i++)
		v[i] = (u16)(__atomic_load_n(&box[i], __ATOMIC_RELAXED) & 0x3FF);
}

void gx_bbox_bp(u32 reg, u32 v)
{
	gx_tri_flush();
	gx_be->bbox_set(reg - BP_BBOX0, v & 0x3FF, (v >> 10) & 0x3FF);
}

u16 gx_bbox_read(u32 i)
{
	gx_sync();
	u16 v[4];
	gx_be->bbox_get(v);
	return v[i & 3];
}

void gx_bbox_gp_reset()
{
	gx_park();
	gx_be->bbox_set(0, 0x3FE, 0);
	gx_be->bbox_set(1, 0x3FE, 0);
	gx_unpark();
}
