//trace driven cache models (prf_cache.h)
#include "prf_cache.h"

bool pc_init(pc_cache* c, u32 lines, u32 ways, u32 mw)
{
	memset(c, 0, sizeof(*c));
	if (!ways || lines < ways || (lines / ways) & (lines / ways - 1))
		return false;
	c->sets = lines / ways;
	c->ways = ways;
	c->mw = mw;
	c->tag = (u64*)malloc(lines * sizeof(u64));
	c->age = (u64*)calloc(lines, 8);
	c->valid = (u64*)calloc((size_t)lines * mw + 1, 8);
	c->dirty = (u64*)calloc((size_t)lines * mw + 1, 8);
	if (!c->tag || !c->age || !c->valid || !c->dirty)
		return false;
	pc_clear(c);
	return true;
}

void pc_free(pc_cache* c)
{
	free(c->tag);
	free(c->age);
	free(c->valid);
	free(c->dirty);
	memset(c, 0, sizeof(*c));
}

void pc_clear(pc_cache* c)
{
	u32 n = c->sets * c->ways;
	memset(c->tag, 0xFF, n * sizeof(u64));
	memset(c->age, 0, n * 8);
	memset(c->valid, 0, (size_t)n * c->mw * 8);
	memset(c->dirty, 0, (size_t)n * c->mw * 8);
	c->clk = 0;
}

s32 pc_find(const pc_cache* c, u64 key)
{
	u32 b = (u32)(key & (c->sets - 1)) * c->ways;
	for (u32 i = 0; i < c->ways; i++)
		if (c->tag[b + i] == key)
			return (s32)(b + i);
	return -1;
}

u32 pc_get(pc_cache* c, u64 key, bool* hit, u64* vt, u64* vd)
{
	u32 b = (u32)(key & (c->sets - 1)) * c->ways, v = b;
	c->clk++;
	for (u32 i = 0; i < c->ways; i++)
	{
		u32 l = b + i;
		if (c->tag[l] == key)
		{
			c->age[l] = c->clk;
			*hit = true;
			return l;
		}
		//an empty way , else the oldest
		if (c->tag[v] != ~0ull && (c->tag[l] == ~0ull || c->age[l] < c->age[v]))
			v = l;
	}
	*hit = false;
	*vt = c->tag[v];
	u32 mw = c->mw;
	if (mw)
	{
		memcpy(vd, c->dirty + (size_t)v * mw, mw * 8);
		memset(c->valid + (size_t)v * mw, 0, mw * 8);
		memset(c->dirty + (size_t)v * mw, 0, mw * 8);
	}
	c->tag[v] = key;
	c->age[v] = c->clk;
	return v;
}

//32 byte bursts (8 pixels of a tile row , a byte of the masks) w/ a bit set
static u32 bursts(const u64* m, u32 n)
{
	u32 b = 0;
	for (u32 i = 0; i < n; i++)
		for (u64 v = m[i]; v; v >>= 8)
			b += (v & 0xFF) != 0;
	return b;
}

bool pc_efb_init(pc_efb* e, const pc_efb_cfg* c)
{
	memset(e, 0, sizeof(*e));
	e->c = *c;
	u32 t = c->tile, px = t * t;
	if (t != 8 && t != 16 && t != 32)
		return false;
	e->tx = (PC_EFB_W + t - 1) / t;
	e->ty = (PC_EFB_H + t - 1) / t;
	e->flag = (u8*)calloc(2 * e->tx * e->ty, 1);
	return e->flag && pc_init(&e->k, c->kb * 1024 / (px * 4), c->ways, px / 64);
}

void pc_efb_free(pc_efb* e)
{
	pc_free(&e->k);
	free(e->flag);
	e->flag = 0;
}

#define EFB_MW 16//32x32 tiles

//a tile's color and z lines in neighbouring sets
static INLINE u64 ekey(u32 plane, u32 tile)
{
	return (u64)tile << 1 | plane;
}

void pc_efb_acc(pc_efb* e, u32 plane, u32 tile, u32 w0, u32 n, const u64* rd, const u64* wr, const u64* pw)
{
	pc_cache* k = &e->k;
	u32 mw = k->mw, tb = e->c.tile * e->c.tile * 4;
	bool r = false, w = false;
	for (u32 i = 0; i < n; i++)
	{
		r = r || rd[i];
		w = w || wr[i] || (pw && pw[i]);
	}
	if (!r && !w)
		return;
	e->s.acc++;
	bool hit;
	u64 vt, vd[EFB_MW];
	u32 l = pc_get(k, ekey(plane, tile), &hit, &vt, vd);
	u64 *lv = k->valid + (size_t)l * mw, *ld = k->dirty + (size_t)l * mw;
	if (!hit)
	{
		e->s.miss++;
		if (vt != ~0ull)
			e->s.wb += bursts(vd, mw) * 32;
		//a pending clear : the whole line dirty , valid unless a channel was masked (2)
		u8* f = &e->flag[plane * e->tx * e->ty + tile];
		u8 fc = e->c.fclr ? *f : 0;
		*f = 0;
		if (fc)
			memset(ld, 0xFF, mw * 8);
		if (fc == 1)
			memset(lv, 0xFF, mw * 8);
		else if (r || !e->c.nofetch)
		{
			e->s.fill += tb;
			memset(lv, 0xFF, mw * 8);
		}
	}
	for (u32 i = 0; i < n; i++)
		if (rd[i] & ~lv[w0 + i])
		{
			e->s.miss += hit;
			e->s.fill += tb;
			memset(lv, 0xFF, mw * 8);
			break;
		}
	for (u32 i = 0; i < n; i++)
	{
		lv[w0 + i] |= wr[i];
		ld[w0 + i] |= wr[i] | (pw ? pw[i] : 0);
	}
}

void pc_efb_flush(pc_efb* e, bool zdead)
{
	pc_cache* k = &e->k;
	u32 mw = k->mw, n = k->sets * k->ways;
	for (u32 l = 0; l < n; l++)
		if (k->tag[l] != ~0ull && !(zdead && (k->tag[l] & 1)))
			e->s.wb += bursts(k->dirty + (size_t)l * mw, mw) * 32;
	pc_clear(k);
}

void pc_efb_quad(pc_efb* e, u32 plane, u32 x, u32 y, u32 rd, u32 wr, u32 pw)
{
	u32 t = e->c.tile;
	if (x >= PC_EFB_W || y >= PC_EFB_H)
		return;
	u32 tile = (y / t) * e->tx + x / t, i0 = (y % t) * t + x % t;
	//y even : both rows in one word (8 rows of 8 , 4 of 16 , 2 of 32)
	u32 sh = i0 & 63;
	u64 r = 0, w = 0, p = 0;
	for (u32 i = 0; i < 4; i++)
	{
		u32 b = sh + (i & 1) + (i >> 1) * t;
		r |= (u64)(rd >> i & 1) << b;
		w |= (u64)(wr >> i & 1) << b;
		p |= (u64)(pw >> i & 1) << b;
	}
	pc_efb_acc(e, plane, tile, i0 >> 6, 1, &r, &w, &p);
}

//the pixels of tile in the rect , words m (EFB_MW) , true : all of the tile's (in the efb)
static bool tile_rect(const pc_efb* e, u32 tile, u32 x0, u32 y0, u32 x1, u32 y1, u64* m)
{
	u32 t = e->c.tile, tx = (tile % e->tx) * t, ty = (tile / e->tx) * t;
	u32 cx0 = x0 > tx ? x0 : tx, cx1 = x1 < tx + t - 1 ? x1 : tx + t - 1;
	u32 cy0 = y0 > ty ? y0 : ty, cy1 = y1 < ty + t - 1 ? y1 : ty + t - 1;
	u32 ex1 = tx + t - 1 < PC_EFB_W - 1 ? tx + t - 1 : PC_EFB_W - 1, ey1 = ty + t - 1 < PC_EFB_H - 1 ? ty + t - 1 : PC_EFB_H - 1;
	memset(m, 0, EFB_MW * 8);
	if (cx0 > cx1 || cy0 > cy1)
		return false;
	//a row (<= 32 pixels) is in one word
	u64 r = ((1ull << (cx1 - cx0 + 1)) - 1);
	for (u32 y = cy0; y <= cy1; y++)
	{
		u32 i = (y - ty) * t + (cx0 - tx);
		m[i >> 6] |= r << (i & 63);
	}
	return cx0 == tx && cx1 >= ex1 && cy0 == ty && cy1 >= ey1;
}

static bool rect_clip(u32& x0, u32& y0, u32& x1, u32& y1)
{
	if (x1 >= PC_EFB_W)
		x1 = PC_EFB_W - 1;
	if (y1 >= PC_EFB_H)
		y1 = PC_EFB_H - 1;
	return x0 <= x1 && y0 <= y1;
}

void pc_efb_clear(pc_efb* e, u32 plane, u32 x0, u32 y0, u32 x1, u32 y1, bool part)
{
	if (!rect_clip(x0, y0, x1, y1))
		return;
	u32 t = e->c.tile, mw = e->k.mw;
	u64 m[EFB_MW], z[EFB_MW];
	memset(z, 0, sizeof(z));
	for (u32 by = y0 / t; by <= y1 / t; by++)
		for (u32 bx = x0 / t; bx <= x1 / t; bx++)
		{
			u32 tile = by * e->tx + bx;
			bool full = tile_rect(e, tile, x0, y0, x1, y1, m);
			u8* f = &e->flag[plane * e->tx * e->ty + tile];
			s32 l = pc_find(&e->k, ekey(plane, tile));
			//a channel masked : a pending clear stays one , a tile not here flagged 2 (its other bytes in ddr3) , a
			//line here takes it byte masked
			if (full && e->c.fclr && part && (*f || l < 0))
				*f = *f ? *f : 2;
			else if (full && e->c.fclr && !part)
			{
				*f = 1;
				if (l >= 0)
				{
					e->k.tag[l] = ~0ull;
					memset(e->k.valid + (size_t)l * mw, 0, mw * 8);
					memset(e->k.dirty + (size_t)l * mw, 0, mw * 8);
				}
			}
			else if (part)
				pc_efb_acc(e, plane, tile, 0, mw, z, z, m);
			else
				pc_efb_acc(e, plane, tile, 0, mw, z, m, 0);
		}
}

void pc_efb_copy(pc_efb* e, u32 plane, u32 x0, u32 y0, u32 x1, u32 y1)
{
	if (!rect_clip(x0, y0, x1, y1))
		return;
	u32 t = e->c.tile, mw = e->k.mw, tb = t * t * 4;
	u64 m[EFB_MW];
	for (u32 by = y0 / t; by <= y1 / t; by++)
		for (u32 bx = x0 / t; bx <= x1 / t; bx++)
		{
			u32 tile = by * e->tx + bx;
			tile_rect(e, tile, x0, y0, x1, y1, m);
			s32 l = pc_find(&e->k, ekey(plane, tile));
			if (l >= 0)
			{
				u64* lv = e->k.valid + (size_t)l * mw;
				for (u32 i = 0; i < mw; i++)
					if (m[i] & ~lv[i])
					{
						e->s.fill += tb;
						memset(lv, 0xFF, mw * 8);
						break;
					}
			}
			else if (!(e->c.fclr && e->flag[plane * e->tx * e->ty + tile] == 1))
				e->s.crd += bursts(m, mw) * 32;
		}
}

void pc_eq_init(pc_eq* q, u32 tile)
{
	q->tile = tile;
	q->bin = -1;
	q->n = 0;
}

void pc_eq_flush(pc_eq* q, pc_efb* e, u32 ne)
{
	for (u32 i = 0; i < q->n; i++)
	{
		const pc_eq_ent* k = &q->k[i];
		for (u32 j = 0; j < ne; j++)
			pc_efb_acc(&e[j], k->plane, k->tile, k->w0, k->w1 - k->w0 + 1, k->rd + k->w0, k->wr + k->w0, k->pw + k->w0);
	}
	q->n = 0;
	q->bin = -1;
}

void pc_eq_quad(pc_eq* q, pc_efb* e, u32 ne, u32 plane, u32 x, u32 y, u32 rd, u32 wr, u32 pw)
{
	if (x >= PC_EFB_W || y >= PC_EFB_H || !(rd | wr | pw))
		return;
	s32 bin = (s32)((y >> 5) * 32 + (x >> 5));
	if (bin != q->bin)
	{
		pc_eq_flush(q, e, ne);
		q->bin = bin;
	}
	u32 t = q->tile, tile = (y / t) * ((PC_EFB_W + t - 1) / t) + x / t, i0 = (y % t) * t + x % t, w = i0 >> 6, sh = i0 & 63;
	u64 r = 0, m = 0, p = 0;
	for (u32 i = 0; i < 4; i++)
	{
		u32 b = sh + (i & 1) + (i >> 1) * t;
		r |= (u64)(rd >> i & 1) << b;
		m |= (u64)(wr >> i & 1) << b;
		p |= (u64)(pw >> i & 1) << b;
	}
	u32 i = 0;
	while (i < q->n && (q->k[i].tile != tile || q->k[i].plane != plane))
		i++;
	if (i == q->n)
	{
		if (q->n == PC_EQ_N)
		{
			pc_eq_flush(q, e, ne);
			q->bin = bin;
			i = 0;
		}
		pc_eq_ent* k = &q->k[q->n++];
		k->plane = plane;
		k->tile = tile;
		k->w0 = k->w1 = w;
		memset(k->rd, 0, sizeof(k->rd));
		memset(k->wr, 0, sizeof(k->wr));
		memset(k->pw, 0, sizeof(k->pw));
	}
	pc_eq_ent* k = &q->k[i];
	k->w0 = w < k->w0 ? w : k->w0;
	k->w1 = w > k->w1 ? w : k->w1;
	k->rd[w] |= r & ~k->wr[w];
	k->wr[w] |= m;
	k->pw[w] |= p & ~k->wr[w];
}

bool pc_tex_init(pc_tex* t, u32 kb, u32 ways)
{
	memset(t, 0, sizeof(*t));
	t->kb = kb;
	t->ways = ways;
	return pc_init(&t->k, kb * 1024 / 32, ways, 0);
}

void pc_tex_free(pc_tex* t)
{
	pc_free(&t->k);
}

void pc_tex_acc(pc_tex* t, u32 line)
{
	bool hit;
	u64 vt;
	t->s.acc++;
	pc_get(&t->k, line, &hit, &vt, 0);
	if (!hit)
	{
		t->s.miss++;
		t->s.fill += 32;
	}
}

void pc_tex_inval(pc_tex* t)
{
	pc_clear(&t->k);
}
