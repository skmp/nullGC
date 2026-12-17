//trace -> frames : the records of one frame (up to and incl. an xfb copy) grouped by draw and tile
#include "gxs.h"
#include <string.h>
#include <algorithm>

void gxs_frame::clear()
{
	ops.clear();
	draws.clear();
	copies.clear();
	prims.clear();
	quads.clear();
	fetches.clear();
	taps.clear();
	xfb = false;
}

bool gxs_open(gxs_reader* r, const char* path)
{
	r->states.clear();
	r->cur_state = 0;
	r->eof = false;
	return gxt_open(&r->f, path);
}

bool gxs_frame_read(gxs_reader* r, gxs_frame* fr)
{
	fr->clear();
	if (r->eof)
		return false;
	gxt_rec rec;
	gxs_draw* d = 0;
	gxs_tl* tl = 0;
	gxs_prim* p = 0;
	gxs_quad* q = 0;
	uint32_t tx = 0, ty = 0;
	bool any = false;
	int ls = -1, lo = -1;//the last sync op , the last one not observed yet
	while (gxt_next(&r->f, &rec))
	{
		any = true;
		switch (rec.type)
		{
		case GXT_STATE: {
			gxt_state s;
			if (!gxt_state_dec(&rec, &s))
				break;
			if (r->states.size() < s.id)
				r->states.resize(s.id);
			r->states[s.id - 1] = s;
			break;
		}
		case GXT_DRAW: {
			gxt_draw dd;
			if (!gxt_draw_dec(&rec, &dd) || dd.state == 0 || dd.state > r->states.size())
				break;
			const gxt_state& s = r->states[dd.state - 1];
			fr->ops.push_back({ GXS_DRAW, (uint32_t)fr->draws.size() });
			fr->draws.emplace_back();
			d = &fr->draws.back();
			d->flags = s.flags;
			d->ntev = s.ntev;
			d->zfunc = s.zfunc;
			d->state = s.id;
			{
				uint32_t ntex = std::min(s.genmode & 15, 8u), ncol = std::min((s.genmode >> 4) & 7, 2u);
				d->prim_b = (21 + 12 * ncol + 18 * ntex) * 4;
			}
			d->ovw = gxt_state_overwrite(&s);
			memset(d->tlx, -1, sizeof(d->tlx));
			tl = 0;
			p = 0;
			q = 0;
			break;
		}
		case GXT_TILE: {
			gxt_tile t;
			if (!d || !gxt_tile_dec(&rec, r->f.efb_w, r->f.tile, &t) || t.idx >= 340)
				break;
			if (d->tlx[t.idx] < 0)
			{
				d->tlx[t.idx] = (int)d->tl.size();
				d->tl.emplace_back();
				d->tl.back().tile = t.idx;
			}
			tl = &d->tl[d->tlx[t.idx]];
			tx = t.x;
			ty = t.y;
			break;
		}
		case GXT_PRIM: {
			gxt_prim pp;
			if (!tl || !gxt_prim_dec(&rec, &pp))
				break;
			tl->prims.push_back((uint32_t)fr->prims.size());
			fr->prims.push_back({ pp.x0 <= pp.x1 && pp.y0 <= pp.y1 ? (uint32_t)(pp.y1 - pp.y0 + 1) : 0,
			                      (uint32_t)fr->quads.size(), 0 });
			p = &fr->prims.back();
			break;
		}
		case GXT_QUAD: {
			gxt_quad qq;
			if (!p || !gxt_quad_dec(&rec, &qq))
				break;
			fr->quads.push_back({ qq.x - tx, qq.y - ty, qq.shaded, qq.written, (uint32_t)fr->fetches.size(), 0 });
			q = &fr->quads.back();
			p->nq++;
			break;
		}
		case GXT_FETCH: {
			gxt_fetch f;
			if (!q || !gxt_fetch_dec(&rec, &f))
				break;
			fr->fetches.push_back({ f.flags, f.fmt, f.mask, f.per, (uint32_t)fr->taps.size() });
			fr->taps.insert(fr->taps.end(), f.a, f.a + f.n);
			q->nf++;
			break;
		}
		case GXT_COPY: {
			gxt_copy c;
			if (!gxt_copy_dec(&rec, &c))
				break;
			fr->ops.push_back({ GXS_COPY, (uint32_t)fr->copies.size() });
			fr->copies.push_back(c);
			d = 0;
			if (c.xfb)
			{
				fr->xfb = true;
				return true;
			}
			break;
		}
		case GXT_SYNC:
			ls = lo = (int)fr->ops.size();
			fr->ops.push_back({ GXS_SYNC, 3 });
			d = 0;
			break;
		case GXT_PE:
			if (rec.n < 2)
				break;
			if (rec.w[0] <= GXT_PE_TOKEN_INT && ls >= 0)
				fr->ops[ls].i = (fr->ops[ls].i & ~GXS_SY_KIND) | rec.w[0];
			else if (rec.w[0] > GXT_PE_TOKEN_INT && lo >= 0)
			{
				fr->ops[lo].i |= GXS_SY_OBS;
				lo = -1;
			}
			break;
		case GXT_INVAL:
			fr->ops.push_back({ GXS_INVAL, 0 });
			d = 0;
			break;
		case GXT_EFB:
			fr->ops.push_back({ GXS_EFB, 0 });
			d = 0;
			break;
		case GXT_RESET:
			fr->ops.push_back({ GXS_RESET, 0 });
			d = 0;
			break;
		case GXT_PRELOAD: {
			gxt_preload pl;
			if (gxt_preload_dec(&rec, &pl))
				fr->ops.push_back({ GXS_LOAD, pl.bytes });
			break;
		}
		case GXT_TLUT: {
			gxt_tlut t;
			if (gxt_tlut_dec(&rec, &t))
				fr->ops.push_back({ GXS_LOAD, t.bytes });
			break;
		}
		}
	}
	r->eof = true;
	return any && !fr->ops.empty();
}
