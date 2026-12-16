//sw renderer trace reader (gxt_read.h)
#include "gxt_read.h"
#include <stdlib.h>
#include <string.h>

static bool rd(gxt_file* t, uint32_t* w, uint32_t n)
{
	uint8_t b[256];
	while (n)
	{
		uint32_t k = n < 64 ? n : 64;
		if (fread(b, 4, k, t->f) != k)
			return false;
		for (uint32_t i = 0; i < k; i++)
			w[i] = (uint32_t)b[i * 4] | (uint32_t)b[i * 4 + 1] << 8 | (uint32_t)b[i * 4 + 2] << 16 | (uint32_t)b[i * 4 + 3] << 24;
		w += k;
		n -= k;
	}
	return true;
}

bool gxt_open(gxt_file* t, const char* path)
{
	memset(t, 0, sizeof(*t));
	t->f = fopen(path, "rb");
	if (!t->f)
		return false;
	uint32_t h[6];
	if (!rd(t, h, 6) || h[0] != GXT_MAGIC || h[1] != GXT_VERSION)
	{
		fclose(t->f);
		t->f = 0;
		t->err = true;
		return false;
	}
	t->version = h[1];
	t->efb_w = h[2];
	t->efb_h = h[3];
	t->tile = h[4];
	return true;
}

bool gxt_next(gxt_file* t, gxt_rec* r)
{
	uint32_t h;
	if (!t->f || !rd(t, &h, 1))
		return false;
	r->type = h & 0xFF;
	r->n = h >> 8;
	if (r->n > t->cap)
	{
		uint32_t c = r->n < 256 ? 256 : r->n;
		uint32_t* w = (uint32_t*)realloc(t->w, c * 4);
		if (!w)
		{
			t->err = true;
			return false;
		}
		t->w = w;
		t->cap = c;
	}
	if (!rd(t, t->w, r->n))
	{
		t->err = true;
		return false;
	}
	r->w = t->w;
	return true;
}

void gxt_close(gxt_file* t)
{
	if (t->f)
		fclose(t->f);
	free(t->w);
	memset(t, 0, sizeof(*t));
}

bool gxt_state_dec(const gxt_rec* r, gxt_state* s)
{
	const uint32_t* w = r->w;
	if (r->type != GXT_STATE || r->n < 17)
		return false;
	memset(s, 0, sizeof(*s));
	s->id = w[0];
	s->seq = w[1];
	uint32_t* raw[12] = { &s->genmode, &s->pe_ctrl, &s->zmode, &s->blend, &s->const_alpha, &s->alpha_test,
	                      &s->ztex1, &s->field_mask, &s->fog, &s->sc_tl, &s->sc_br, &s->sc_ofs };
	for (uint32_t i = 0; i < 12; i++)
		*raw[i] = w[2 + i];
	s->flags = w[14];
	s->zfunc = w[15] & 7;
	s->fmt = (w[15] >> 4) & 7;
	s->ntev = (w[15] >> 8) & 31;
	s->nind = (w[15] >> 13) & 7;
	s->nslot = (w[15] >> 16) & 31;
	uint32_t n = 16;
	if (s->nslot > 20 || r->n < n + s->nslot + 1)
		return false;
	for (uint32_t i = 0; i < s->nslot; i++)
	{
		uint32_t v = w[n++];
		gxt_slot* f = &s->slot[i];
		f->idx = v & 15;
		f->ind = (v >> 4) & 1;
		f->dep = (v >> 5) & 1;
		f->map = (v >> 8) & 7;
		f->coord = (v >> 12) & 7;
		f->bt = (v >> 16) & 3;
	}
	s->maps = w[n++] & 0xFF;
	for (uint32_t m = 0; m < 8; m++)
	{
		if (!(s->maps >> m & 1))
			continue;
		if (r->n < n + 7)
			return false;
		gxt_map* p = &s->map[m];
		p->fmt = w[n] & 15;
		p->ok = (w[n] >> 4) & 1;
		p->tmem = (w[n] >> 5) & 1;
		p->nlev = (w[n] >> 8) & 31;
		p->w = w[n + 1] & 0xFFFF;
		p->h = w[n + 1] >> 16;
		p->a = w[n + 2];
		p->b = w[n + 3];
		p->tlut = w[n + 4];
		p->mode0 = w[n + 5];
		p->mode1 = w[n + 6];
		n += 7;
	}
	return true;
}

bool gxt_state_overwrite(const gxt_state* s)
{
	uint32_t need = GXT_S_ZEN | GXT_S_ZUPD | GXT_S_EARLY | GXT_S_CUPD;
	uint32_t bad = GXT_S_AKILL | GXT_S_ZTEX | GXT_S_BLEND | GXT_S_LOGIC | GXT_S_SUB;
	return (s->flags & need) == need && !(s->flags & bad);
}

bool gxt_draw_dec(const gxt_rec* r, gxt_draw* d)
{
	if (r->type != GXT_DRAW || r->n < 3)
		return false;
	d->id = r->w[0];
	d->state = r->w[1];
	d->ntri = r->w[2];
	return true;
}

bool gxt_tile_dec(const gxt_rec* r, uint32_t efb_w, uint32_t tile, gxt_tile* t)
{
	if (r->type != GXT_TILE || r->n < 3 || !tile)
		return false;
	uint32_t tx = (efb_w + tile - 1) / tile;
	t->idx = r->w[0];
	t->x = t->idx % tx * tile;
	t->y = t->idx / tx * tile;
	t->nprim = r->w[1];
	t->batch = r->w[2];
	return true;
}

bool gxt_prim_dec(const gxt_rec* r, gxt_prim* p)
{
	if (r->type != GXT_PRIM || r->n < 4)
		return false;
	p->id = r->w[0];
	p->x0 = (int16_t)(r->w[1] & 0xFFFF);
	p->y0 = (int16_t)(r->w[1] >> 16);
	p->x1 = (int16_t)(r->w[2] & 0xFFFF);
	p->y1 = (int16_t)(r->w[2] >> 16);
	p->area = r->w[3];
	return true;
}

bool gxt_quad_dec(const gxt_rec* r, gxt_quad* q)
{
	if (r->type != GXT_QUAD || r->n < 2)
		return false;
	q->x = r->w[0] & 0xFFFF;
	q->y = r->w[0] >> 16;
	uint32_t m = r->w[1];
	q->cov = m & 15;
	q->field = (m >> 4) & 15;
	q->shaded = (m >> 8) & 15;
	q->tev = (m >> 12) & 15;
	q->written = (m >> 16) & 15;
	q->nfetch = (m >> 24) & 31;
	return true;
}

bool gxt_fetch_dec(const gxt_rec* r, gxt_fetch* f)
{
	if (r->type != GXT_FETCH || r->n < 1)
		return false;
	uint32_t v = r->w[0];
	f->slot = v & 31;
	f->map = (v >> 5) & 7;
	f->mask = (v >> 8) & 15;
	f->l0 = (v >> 12) & 15;
	f->flags = (v >> 16) & 0xFF;
	f->fmt = (v >> 24) & 15;
	f->per = (f->flags & GXT_F_LIN ? 4 : 1) * (f->flags & GXT_F_TRI ? 2 : 1);
	f->n = r->n - 1;
	f->a = r->w + 1;
	uint32_t px = (f->mask & 1) + (f->mask >> 1 & 1) + (f->mask >> 2 & 1) + (f->mask >> 3 & 1);
	return f->n == (f->flags & GXT_F_NONE ? 0 : px * f->per);
}

bool gxt_copy_dec(const gxt_rec* r, gxt_copy* c)
{
	const uint32_t* w = r->w;
	if (r->type != GXT_COPY || r->n < 16)
		return false;
	c->frame = w[0];
	c->ctrl = w[1];
	c->xfb = (w[1] >> 14) & 1;
	c->clear = (w[1] >> 11) & 1;
	c->stride = (w[5] & 0x3FF) << 5;
	c->clear_ar = w[7];
	c->clear_gb = w[8];
	c->clear_z = w[9];
	c->pe_ctrl = w[10];
	c->zmode = w[11];
	c->blend = w[12];
	c->x = w[13] & 0xFFFF;
	c->y = w[13] >> 16;
	c->w = w[14] & 0xFFFF;
	c->h = w[14] >> 16;
	c->dst = w[15];
	return true;
}

bool gxt_preload_dec(const gxt_rec* r, gxt_preload* p)
{
	if (r->type != GXT_PRELOAD || r->n < 6)
		return false;
	p->ram = r->w[0];
	p->even = r->w[1];
	p->odd = r->w[2];
	p->count = r->w[3];
	p->type = r->w[4];
	p->bytes = r->w[5];
	return true;
}

bool gxt_tlut_dec(const gxt_rec* r, gxt_tlut* t)
{
	if (r->type != GXT_TLUT || r->n < 3)
		return false;
	t->ram = r->w[0];
	t->tmem = r->w[1];
	t->bytes = r->w[2];
	return true;
}

bool gxt_efb_dec(const gxt_rec* r, gxt_efb* e)
{
	if (r->type != GXT_EFB || r->n < 3)
		return false;
	e->x = r->w[0] & 0xFFFF;
	e->y = r->w[0] >> 16;
	e->z = r->w[1] & 1;
	e->write = (r->w[1] >> 1) & 1;
	e->v = r->w[2];
	return true;
}

bool gxt_end_dec(const gxt_rec* r, gxt_end* e)
{
	if (r->type != GXT_END || r->n < GXT_END + 3)
		return false;
	for (uint32_t i = 0; i <= GXT_END; i++)
		e->cnt[i] = r->w[i];
	e->taps = (uint64_t)r->w[GXT_END + 1] | (uint64_t)r->w[GXT_END + 2] << 32;
	e->cnt[GXT_PE] = r->n > GXT_END + 3 ? r->w[GXT_END + 3] : 0;
	return true;
}

uint32_t gxt_blk_bytes(uint32_t fmt)
{
	return fmt == 6 ? 64 : 32;
}

uint32_t gxt_blk_wl(uint32_t fmt)
{
	switch (fmt)
	{
	case 0x0:
	case 0x1:
	case 0x2:
	case 0x8:
	case 0x9:
	case 0xE:
		return 3;
	}
	return 2;
}

uint32_t gxt_blk_hl(uint32_t fmt)
{
	return fmt == 0x0 || fmt == 0x8 || fmt == 0xE ? 3 : 2;
}

const char* gxt_fmt_name(uint32_t fmt)
{
	static const char* n[16] = { "I4", "I8", "IA4", "IA8", "RGB565", "RGB5A3", "RGBA8", "?7",
	                             "CI4", "CI8", "CI14X2", "?B", "?C", "?D", "CMPR", "?F" };
	return n[fmt & 15];
}

const char* gxt_type_name(uint32_t type)
{
	static const char* n[GXT_NTYPES] = { "?", "state", "draw", "tile", "prim", "quad", "fetch", "copy",
	                                     "preload", "tlut", "inval", "sync", "efb", "reset", "end", "pe" };
	return type < GXT_NTYPES ? n[type] : "?";
}
