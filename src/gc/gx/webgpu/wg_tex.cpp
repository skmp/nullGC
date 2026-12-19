//webgpu texture module (wgsl/tex.wgsl) : the texture cache in the tc buffer (raw guest bytes , decoded in
//the shader) , tmem preloads/tlut loads into the tc's tmem image , per state map descriptors
//
//tc : [WG_TC_TMEM , + 1mb) the tmem image (a host copy is kept , loads go through it) , then the ram slots
//  a ram slot holds the raw bytes of every level a map can reach (tex/tex.cpp's image) , keyed like the sw
//  cache (address , format , size , levels) and dropped by the same rules : BP_TEX_INVAL drops every slot ,
//  an efb copy over a slot's bytes drops it only when they don't fit the map's cache regions (tex_cache_bytes ,
//  a wii keeps the cached texels) , else at the next xfb copy , any tmem write (preload , tlut load) drops the ci ones (sw decodes palettes into its images and drops them then , here they are read from
//  tmem at sample time , the drop keeps the ram reread)
//  tmem maps (preloaded) are not cached , the shader reads the tmem image (sw drops its tmem images on
//  every tmem write , same texels)
//  budget : a shadow of the sw cache's keys (w/ palette , tmem maps too) and costs (tex_int.h) , touched
//  when a map is resolved , drops everything when sw would (a miss past TEX_BUDGET) . every live slot has
//  a shadow key costing at least its raw bytes , so the slots fit WG_TC_BYTES (tmem + TEX_BUDGET +
//  TEX_COST_MAX) . sw resolves at the first sample , here when the state is made : a map never sampled
//  (no pixel drawn) counts here only , so the drop can come earlier (it matters only for ram rewritten w/o
//  an invalidate)
//  slots are bump allocated and never rewritten while live ; when tc is full the pending draws are flushed
//  and the live slots compacted from their host copies (stale bytes stay stale , like the sw cache) ; if
//  that is not enough (not expected , see budget) every slot is dropped and reread from ram
//  a slot holds the ram bytes from the base to the end of the furthest level (levels start , overlap and are
//  pitched as tex_lvl_get) ; levels outside ram read as 0 texels (bad mask , the sw decoder's memset)
//maps : only the ones the state samples (tev stages w/ a texture , indirect stages) are resolved ,
//  16 aux words each : flags , w | h << 16 , levels | bad << 16 , bias , min lod , max lod , a , b , tlut
//  (a/b : tc byte offset of level 0 for ram , tmem even/odd byte addresses for preloads)
#include "wg.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/mem/gmem.h"

#define TC_RAM (WG_TC_TMEM + TEX_TMEM_SIZE)
#define TC_END WG_TC_BYTES
#define TS_HASH 1024
#define TEX_LEVELS 11

static_assert(TC_END - TC_RAM >= TEX_BUDGET + TEX_COST_MAX, "tc too small for the texture budget");

//slot key words
enum
{
	K_A,
	K_FMT,
	K_WH,
	K_NLEV,
	K_CACHE,
	K_N
};

struct tc_slot
{
	tc_slot* next;
	u32 key[K_N];
	u32 lo, hi;//ram bytes , [lo , hi)
	u32 ofs, bytes;//in tc
	u32 bad;//levels outside ram
	bool kept;//an efb copy wrote its bytes and it stayed , dropped at the next xfb copy (as sw)
	u8* raw;
};

static tc_slot* hash[TS_HASH];
static u32 top;
static u8* tm;//tmem image (guest byte order)
static bool full_warn;

//sw cache shadow : tex/tex.cpp's key words (src , a , b , fmt , wh , nlev , tlut , cache)
#define G_N 8
#define G_HASH 1024
struct tc_ghost
{
	tc_ghost* next;
	u32 key[G_N];
	u32 lo, hi;
	u32 cost;
	bool kept;
};
static tc_ghost* ghash[G_HASH];
static u32 gbytes;

//drops shadow keys as tex/tex.cpp cache_drop : kind 0 ram ones , 1 tmem or ci ones , 3 all , 4 ram ones over
//[lo , hi) bigger than their cache regions (the others over it marked kept) , 5 the kept ones
static void gdrop(u32 kind, u32 lo = 0, u32 hi = 0)
{
	for (u32 h = 0; h < G_HASH; h++)
	{
		tc_ghost** pp = &ghash[h];
		while (*pp)
		{
			tc_ghost* g = *pp;
			bool ram = g->key[0] == 0;
			bool d = kind == 3 || (kind == 0 && ram) || (kind == 1 && (!ram || tex_fmt_ci(g->key[3]))) || (kind == 5 && g->kept);
			if (kind == 4 && ram && g->lo < hi && lo < g->hi)
			{
				d = g->hi - g->lo > g->key[7];
				g->kept = !d;
			}
			if (d)
			{
				*pp = g->next;
				gbytes -= g->cost;
				free(g);
			}
			else
				pp = &g->next;
		}
	}
}

static void slot_free(tc_slot* s)
{
	free(s->raw);
	free(s);
}

//drops slots : kind 0 all , 1 ci ones , 2 the ones over [lo , hi) bigger than their cache regions (the others over
//it marked kept) , 3 the kept ones
static void drop(u32 kind, u32 lo = 0, u32 hi = 0)
{
	for (u32 h = 0; h < TS_HASH; h++)
	{
		tc_slot** pp = &hash[h];
		while (*pp)
		{
			tc_slot* s = *pp;
			bool d = kind == 0 || (kind == 1 && tex_fmt_ci(s->key[K_FMT])) || (kind == 3 && s->kept);
			if (kind == 2 && s->lo < hi && lo < s->hi)
			{
				d = s->hi - s->lo > s->key[K_CACHE];
				s->kept = !d;
			}
			if (d)
			{
				*pp = s->next;
				slot_free(s);
			}
			else
				pp = &s->next;
		}
	}
}

//tmem [a , a + n) -> tc , wraps at 1mb
static void tm_up(u32 a, u32 n)
{
	a &= TEX_TMEM_MASK;
	while (n)
	{
		u32 k = TEX_TMEM_SIZE - a < n ? TEX_TMEM_SIZE - a : n;
		wg_write(WG_B_TC, WG_TC_TMEM + a, tm + a, k);
		a = (a + k) & TEX_TMEM_MASK;
		n -= k;
	}
}

bool wg_tex_init()
{
	tm = (u8*)calloc(TEX_TMEM_SIZE, 1);
	top = TC_RAM;
	return tm != 0;
}

void wg_tex_reset()
{
	drop(0);
	gdrop(3);
	top = TC_RAM;
	full_warn = false;
	memset(tm, 0, TEX_TMEM_SIZE);
	tm_up(0, TEX_TMEM_SIZE);
}

void wg_tex_term()
{
	drop(0);
	gdrop(3);
	free(tm);
	tm = 0;
}

//ram -> tmem , n 32 byte lines , dst wraps at 1mb , nibble order of preload type t (tex/tex.cpp tmem_load) , up : then
//-> tc
static void tmem_load(u32 dst, u32 pa, u32 n, u32 t, bool up = true)
{
	pa &= GX_PA_MASK;
	bool ok = gx_ram_ok(pa, n * 32);
	for (u32 i = 0; i < n; i++)
	{
		u8* d = tm + ((dst + i * 32) & TEX_TMEM_MASK);
		u8 r[32];
		if (ok)
			g_copy_out(r, pa + i * 32, 32);
		else
			memset(r, 0, 32);
		if (t < 2)
			for (u32 b = 0; b < 32; b++)
			{
				u32 q0 = tex_pre_nib(t, b * 2), q1 = tex_pre_nib(t, b * 2 + 1);
				u32 h = (r[q0 >> 1] >> (q0 & 1 ? 0 : 4)) & 15, l = (r[q1 >> 1] >> (q1 & 1 ? 0 : 4)) & 15;
				d[b] = (u8)(h << 4 | l);
			}
		else
			memcpy(d, r, 32);
	}
	if (up)
		tm_up(dst, n * 32 < TEX_TMEM_SIZE ? n * 32 : TEX_TMEM_SIZE);
}

//BP_PRELOAD / BP_TLUT_LOAD / BP_TEX_INVAL , regs as tex/tex.cpp's tex_preload/tex_tlut_load
void wg_tex_op(const gx_snap* st, u32 reg)
{
	if (reg == BP_PRELOAD)
	{
		u32 pa = (st->bp[BP_PRELOAD_ADDR] & 0xFFFFFF) << 5;
		u32 even = (st->bp[BP_PRELOAD_EVEN] & 0x7FFF) << 5;
		u32 odd = (st->bp[BP_PRELOAD_ODD] & 0x7FFF) << 5;
		u32 v = st->bp[BP_PRELOAD];
		u32 n = v & 0x7FFF, t = (v >> 15) & 3;
		if (t == 3)
		{
			for (u32 i = 0; i < n; i++)
			{
				tmem_load(even + i * 32, pa + i * 64, 1, 3, false);
				tmem_load(odd + i * 32, pa + i * 64 + 32, 1, 3, false);
			}
			//both halves once (the lines in ram order above , an overlap ends the same)
			tm_up(even, n * 32 < TEX_TMEM_SIZE ? n * 32 : TEX_TMEM_SIZE);
			tm_up(odd, n * 32 < TEX_TMEM_SIZE ? n * 32 : TEX_TMEM_SIZE);
		}
		else
			tmem_load(even, pa, n, t);
		drop(1);
		gdrop(1);
	}
	else if (reg == BP_TLUT_LOAD)
	{
		//entry e of n lines -> tlut line (r * 16 + e) & 0x3FFF , 16 times (tex/tex.cpp tex_tlut_load)
		u32 pa = ((st->bp[BP_TLUT_ADDR] & 0xFFFFFF) << 5) & GX_PA_MASK;
		u32 v = st->bp[BP_TLUT_LOAD];
		u32 n = (v >> 10) & 0x7FF;
		if (n)
		{
			n = ((n - 1) & 0x3FF) + 1;
			bool ok = gx_ram_ok(pa, n * 32);
			for (u32 e = 0; e < n * 16; e++)
			{
				u8 x[2] = { 0, 0 };
				if (ok)
					g_copy_out(x, pa + e * 2, 2);
				u8* d = tm + TEX_TLUT_BASE + ((((v & 0x3FF) << 4) + e) & (TEX_TLUT_LINES - 1)) * 32;
				for (u32 i = 0; i < 16; i++)
				{
					d[i * 2] = x[0];
					d[i * 2 + 1] = x[1];
				}
			}
			//the lines written , wrapping in the odd half
			u32 l0 = (v & 0x3FF) << 4, c = n * 16, c0 = c < TEX_TLUT_LINES - l0 ? c : TEX_TLUT_LINES - l0;
			tm_up(TEX_TLUT_BASE + l0 * 32, c0 * 32);
			if (c > c0)
				tm_up(TEX_TLUT_BASE, (c - c0) * 32);
		}
		drop(1);
		gdrop(1);
	}
	else if (reg == BP_TEX_INVAL)
	{
		drop(0);
		gdrop(0);
	}
}

//an efb copy keeps the slots over it that fit their cache regions (stale until BP_TEX_INVAL , as a wii , or the next
//xfb copy , as sw)
void wg_tc_ram_written(u32 pa, u32 n)
{
	pa &= GX_PA_MASK;
	drop(2, pa, pa + n);
	gdrop(4, pa, pa + n);
}

void wg_tc_xfb_copied()
{
	drop(3);
	gdrop(5);
}

//level l of a ram map : its bytes [*a , *b) from the base (tex_lvl_get)
static void lvl_range(u32 fmt, u32 w, u32 h, u32 l, u32* a, u32* b)
{
	tex_lvl v;
	tex_lvl_get(fmt, w, h, l, false, &v);
	*a = v.blk * (fmt == 6 ? 64 : 32);
	*b = *a + tex_lvl_span(fmt, &v);
}

//ram bytes of levels 0 .. nlev - 1 from the base , to the end of the furthest one
static u32 span(u32 fmt, u32 w, u32 h, u32 nlev)
{
	u32 e = 0;
	for (u32 l = 0; l < nlev; l++)
	{
		u32 a, b;
		lvl_range(fmt, w, h, l, &a, &b);
		e = b > e ? b : e;
	}
	return e;
}

static u32 key_hash(const u32* k)
{
	u32 h = 0x811C9DC5;
	for (u32 i = 0; i < K_N; i++)
		h = (h ^ k[i]) * 0x01000193;
	return (h ^ (h >> 16)) & (TS_HASH - 1);
}

//flush , then the live slots moved down to TC_RAM (host copies -> tc) . true : a slot moved
static bool compact()
{
	wg_flush();
	u32 n = 0;
	for (u32 h = 0; h < TS_HASH; h++)
		for (tc_slot* s = hash[h]; s; s = s->next)
			n++;
	tc_slot** v = (tc_slot**)malloc((n ? n : 1) * sizeof(tc_slot*));
	n = 0;
	for (u32 h = 0; h < TS_HASH; h++)
		for (tc_slot* s = hash[h]; s; s = s->next)
			v[n++] = s;
	//by offset , so moves only go down
	for (u32 i = 1; i < n; i++)
		for (u32 j = i; j && v[j - 1]->ofs > v[j]->ofs; j--)
		{
			tc_slot* t = v[j];
			v[j] = v[j - 1];
			v[j - 1] = t;
		}
	top = TC_RAM;
	bool mv = false;
	for (u32 i = 0; i < n; i++)
	{
		if (v[i]->ofs != top)
		{
			v[i]->ofs = top;
			wg_write(WG_B_TC, top, v[i]->raw, v[i]->bytes);
			mv = true;
		}
		top += v[i]->bytes;
	}
	free(v);
	return mv;
}

//the shadow key k (G_N words) used , as tex/tex.cpp img_get . true : the cache was dropped (sw's budget) ,
//every slot too (the pending draws flushed first)
static bool ghost_touch(const u32* k)
{
	u32 h = 0x811C9DC5;
	for (u32 i = 0; i < G_N; i++)
		h = (h ^ k[i]) * 0x01000193;
	h = (h ^ (h >> 16)) & (G_HASH - 1);
	for (tc_ghost* g = ghash[h]; g; g = g->next)
		if (!memcmp(g->key, k, sizeof(g->key)))
			return false;
	bool dropped = false;
	if (gbytes > TEX_BUDGET)
	{
		wg_flush();
		gdrop(3);
		drop(0);
		top = TC_RAM;
		dropped = true;
	}
	tc_ghost* g = (tc_ghost*)calloc(1, sizeof(tc_ghost));
	if (!g)
		return dropped;
	memcpy(g->key, k, sizeof(g->key));
	g->cost = tex_img_cost(k[3], k[4] & 0xFFFF, k[4] >> 16, k[5]);
	g->lo = k[1] & GX_PA_MASK;
	g->hi = (k[1] + (k[0] ? 0 : span(k[3], k[4] & 0xFFFF, k[4] >> 16, k[5]))) & GX_PA_MASK;
	gbytes += g->cost;
	g->next = ghash[h];
	ghash[h] = g;
	return dropped;
}

//the slot for key k , uploaded on first use . 0 : no room ; *moved : slots moved or were dropped (the
//caller starts over)
static tc_slot* slot_get(const u32* k, bool* moved)
{
	u32 h = key_hash(k);
	for (tc_slot* s = hash[h]; s; s = s->next)
		if (!memcmp(s->key, k, sizeof(s->key)))
			return s;
	u32 fmt = k[K_FMT], w = k[K_WH] & 0xFFFF, hh = k[K_WH] >> 16;
	u32 n = span(fmt, w, hh, k[K_NLEV]);
	if (top + n > TC_END)
	{
		*moved = compact();
		if (top + n > TC_END)
		{
			//(pending draws flushed by compact)
			drop(0);
			top = TC_RAM;
			*moved = true;
			if (top + n > TC_END)
				return 0;
		}
	}
	tc_slot* s = (tc_slot*)calloc(1, sizeof(tc_slot));
	u8* raw = (u8*)calloc(n, 1);
	if (!s || !raw)
	{
		free(s);
		free(raw);
		return 0;
	}
	memcpy(s->key, k, sizeof(s->key));
	s->raw = raw;
	s->bytes = n;
	s->ofs = top;
	top += n;
	//levels as tex/tex.cpp img_make + tex_dec_level read them , at their offsets from the base (tex_lvl_get)
	for (u32 l = 0; l < k[K_NLEV]; l++)
	{
		u32 o, e;
		lvl_range(fmt, w, hh, l, &o, &e);
		u32 pa = (k[K_A] + o) & GX_PA_MASK;
		if (gx_ram_ok(pa, e - o))
			g_copy_out(raw + o, pa, e - o);
		else
			s->bad |= 1 << l;
	}
	s->lo = k[K_A] & GX_PA_MASK;
	s->hi = (k[K_A] + n) & GX_PA_MASK;
	wg_write(WG_B_TC, s->ofs, raw, n);
	s->next = hash[h];
	hash[h] = s;
	return s;
}

//map regs as tex/tex.cpp map_setup . false : the tc moved (compaction) , the caller starts over
static bool map_desc(const gx_snap* st, u32 n, u32* d)
{
	u32 m0 = st->bp[BP_TX(BP_TX_MODE0, n)];
	u32 m1 = st->bp[BP_TX(BP_TX_MODE1, n)];
	u32 i0 = st->bp[BP_TX(BP_TX_IMAGE0, n)];
	u32 i1 = st->bp[BP_TX(BP_TX_IMAGE1, n)];
	u32 i2 = st->bp[BP_TX(BP_TX_IMAGE2, n)];
	u32 i3 = st->bp[BP_TX(BP_TX_IMAGE3, n)];
	u32 tl = st->bp[BP_TX(BP_TX_TLUT, n)];
	u32 min = (m0 >> 5) & 7;
	u32 maxlod = (m1 >> 8) & 0xFF;
	u32 fmt = (i0 >> 20) & 15;
	u32 w = (i0 & 0x3FF) + 1, h = ((i0 >> 10) & 0x3FF) + 1;
	bool pre = ((i1 >> 21) & 1) != 0;
	u32 nlev = tex_nlev(min, maxlod, w, h, pre);
	memset(d, 0, 16 * 4);
	if (!tex_fmt_ok(fmt))
		return true;
	d[0] = 1 | (pre ? 2 : 0) | fmt << 4 | (m0 & 15) << 8 | ((m0 >> 4) & 1) << 12 | min << 13 | ((m0 >> 8) & 1) << 16 | ((tl >> 10) & 3) << 17 | (st->bp[BP_FIELD_MODE] & 1) << 19;
	d[1] = w | h << 16;
	d[3] = (u32)(s32)(s8)((m0 >> 9) & 0xFF);
	d[4] = m1 & 0xFF;
	d[5] = maxlod;
	d[8] = TEX_TLUT_BASE + ((tl & 0x3FF) << 9);
	u32 g[G_N] = { pre ? 1u : 0u, pre ? (i1 & 0x7FFF) << 5 : ((i3 & 0xFFFFFF) << 5) & GX_PA_MASK, pre ? (i2 & 0x7FFF) << 5 : 0,
	               fmt, w | h << 16, nlev, tex_fmt_ci(fmt) ? d[8] | ((tl >> 10) & 3) << 20 : 0, pre ? 0 : tex_cache_bytes(i1, i2) };
	if (ghost_touch(g))
		return false;
	if (pre)
	{
		d[2] = nlev;
		d[6] = (i1 & 0x7FFF) << 5;
		d[7] = (i2 & 0x7FFF) << 5;
		return true;
	}
	u32 k[K_N] = { ((i3 & 0xFFFFFF) << 5) & GX_PA_MASK, fmt, w | h << 16, nlev, tex_cache_bytes(i1, i2) };
	bool moved = false;
	tc_slot* s = slot_get(k, &moved);
	if (moved)
		return false;
	if (!s)
	{
		if (!full_warn)
			printf("gx: webgpu: texture cache full , %ux%u fmt %u not sampled\n", w, h, fmt);
		full_warn = true;
		d[0] = 0;
		return true;
	}
	d[2] = nlev | s->bad << 16;
	d[6] = s->ofs;
	return true;
}

//the maps the state samples (tev/tev.cpp : stages < the GENMODE count w/ a texture , indirect stages)
static u32 used_maps(const gx_snap* st)
{
	u32 g = st->bp[BP_GENMODE];
	u32 n = ((g >> 10) & 15) + 1, nind = (g >> 16) & 7;
	if (nind > 4)
		nind = 4;
	u32 u = 0;
	for (u32 i = 0; i < n; i++)
	{
		u32 o = st->bp[BP_TEV_ORDER + i / 2] >> ((i & 1) * 12);
		if ((o >> 6) & 1)
			u |= 1 << (o & 7);
	}
	for (u32 i = 0; i < nind; i++)
		u |= 1 << ((st->bp[BP_IND_REF] >> (i * 6)) & 7);
	return u;
}

//a compaction or a drop moves the maps resolved before it , then they are resolved again (the second time
//nothing moves)
void wg_tex_state(const gx_snap* st, u32* aux)
{
	u32 u = used_maps(st);
	bool ok = false;
	for (u32 tries = 0; tries < 4 && !ok; tries++)
	{
		ok = true;
		for (u32 n = 0; n < 8 && ok; n++)
		{
			if (u & (1 << n))
				ok = map_desc(st, n, aux + n * 16);
			else
				memset(aux + n * 16, 0, 16 * 4);
		}
	}
	if (!ok)
	{
		if (!full_warn)
			printf("gx: webgpu: texture cache thrashing , maps not sampled\n");
		full_warn = true;
		memset(aux, 0, 128 * 4);
	}
}
