//texture unit : map state (TEX group) , quad lod , level / filter choice , wrap , texel -> (line , byte) , the line
//cache (tags + data , set associative lru , 32 byte lines) , per texel decode , palettes from tmem ; and the queue
//timing (polly2 tex_fetch4_ob style : whole requests queued , misses issued when a request enters the queue ,
//hits served behind misses , results in request order)
//
//bit exact w/ tex.cpp's tex_sample (the spec : COMMANDS.md 10) , but the data path is the hw's : a texel is read
//out of its 32 byte line (guest order) and decoded on its own , nothing is decoded per image
//ram lines are tagged by guest pa , tmem lines by tmem offset (space bit 31)
//the widths are the fewest that keep every texel (COMMANDS.md 6.9)
#include "mdl.h"

//texture formats , tlut formats
enum
{
	TF_I4 = 0,
	TF_I8 = 1,
	TF_IA4 = 2,
	TF_IA8 = 3,
	TF_RGB565 = 4,
	TF_RGB5A3 = 5,
	TF_RGBA8 = 6,
	TF_CI4 = 8,
	TF_CI8 = 9,
	TF_CI14X2 = 10,
	TF_CMPR = 14
};

static bool fmt_ok(u32 f)
{
	return f <= TF_RGBA8 || (f >= TF_CI4 && f <= TF_CI14X2) || f == TF_CMPR;
}

static bool fmt_ci(u32 f)
{
	return f >= TF_CI4 && f <= TF_CI14X2;
}

//block log2 width / height in texels
static u32 blk_wl(u32 f)
{
	return f == TF_I4 || f == TF_CI4 || f == TF_I8 || f == TF_CI8 || f == TF_IA4 || f == TF_CMPR ? 3 : 2;
}

static u32 blk_hl(u32 f)
{
	return f == TF_I4 || f == TF_CI4 || f == TF_CMPR ? 3 : 2;
}

static u32 level_bytes(u32 f, u32 w, u32 h)
{
	u32 wl = blk_wl(f), hl = blk_hl(f);
	return ((w + (1 << wl) - 1) >> wl) * ((h + (1 << hl) - 1) >> hl) * (f == TF_RGBA8 ? 64 : 32);
}

static u32 ilog2(u32 v)
{
	u32 r = 0;
	while (v >>= 1)
		r++;
	return r;
}

void mdl_tex_setup(mdl_map* mp, const gx_snap* st, u32 n, const mdl* m)
{
	u32 m0 = st->bp[BP_TX(BP_TX_MODE0, n)], m1 = st->bp[BP_TX(BP_TX_MODE1, n)];
	u32 i0 = st->bp[BP_TX(BP_TX_IMAGE0, n)], i1 = st->bp[BP_TX(BP_TX_IMAGE1, n)];
	u32 i2 = st->bp[BP_TX(BP_TX_IMAGE2, n)], i3 = st->bp[BP_TX(BP_TX_IMAGE3, n)];
	u32 tl = st->bp[BP_TX(BP_TX_TLUT, n)];
	memset(mp, 0, sizeof(*mp));
	mp->wrap_s = m0 & 3;
	mp->wrap_t = (m0 >> 2) & 3;
	mp->mag = (m0 >> 4) & 1;
	mp->min = (m0 >> 5) & 7;
	mp->diag = (m0 >> 8) & 1;
	mp->field = st->bp[BP_FIELD_MODE] & 1;
	mp->bias = (s32)(s8)((m0 >> 9) & 0xFF);
	mp->minlod = m1 & 0xFF;
	mp->maxlod = (m1 >> 8) & 0xFF;
	mp->fmt = (i0 >> 20) & 15;
	u32 w = (i0 & 0x3FF) + 1, h = ((i0 >> 10) & 0x3FF) + 1;
	mp->tmem = (i1 >> 21) & 1;
	//levels : to ceil(max lod) , preloaded to the 1x1 one (top) , ram to level 10 (past top : 1x1 levels , tex_nlev)
	u32 top = ilog2(w > h ? w : h);
	mp->nlev = 1;
	if (mp->min & 3)
	{
		u32 ml = ((u32)mp->maxlod + 15) >> 4, last = mp->tmem ? top : MDL_LEVELS - 1;
		mp->nlev = (ml < last ? ml : last) + 1;
	}
	mp->ok = fmt_ok(mp->fmt);
	if (fmt_ci(mp->fmt))
	{
		mp->tlut = 0x80000 + ((tl & 0x3FF) << 9);
		mp->tlut_fmt = (tl >> 10) & 3;
	}
	//level walk as img_make : ram levels follow each other (past the 1x1 one and past level max(top + 1 , 3) : at the
	//base address) , preloaded rgba8 keeps the ar / gb split , other preloaded levels alternate even / odd
	u32 a = mp->tmem ? (i1 & 0x7FFF) << 5 : ((i3 & 0xFFFFFF) << 5) & MDL_PA_MASK, a0 = a;
	u32 b = mp->tmem ? (i2 & 0x7FFF) << 5 : 0;
	for (u32 l = 0; l < mp->nlev; l++)
	{
		mdl_lvl* v = &mp->l[l];
		v->w = w >> l ? w >> l : 1;
		v->h = h >> l ? h >> l : 1;
		u32 sz = level_bytes(mp->fmt, v->w, v->h);
		if (!mp->tmem)
		{
			v->a = (l > top + 1 && l > 3 ? a0 : a) & MDL_PA_MASK;
			v->ok = mdl_ram_ok(m, v->a, sz);
			a += sz;
		}
		else
		{
			v->a = a;
			v->b = b;
			v->ok = true;
			if (mp->fmt == TF_RGBA8)
			{
				a += sz / 2;
				b += sz / 2;
			}
			else
			{
				u32 t = b;
				b = a + sz;
				a = t;
			}
		}
	}
}

//line cache

void mdl_tc_drop(mdl* m, u32 kind, u32 lo, u32 hi)
{
	for (mdl_line& l : m->tc)
	{
		if (l.tag == ~0u)
			continue;
		bool tm = l.tag >> 31;
		u32 a = (l.tag & 0x7FFFFFFF) << 5;
		bool d = kind == 0 ? !tm : kind == 1   ? tm
		                           : kind == 2 ? true
		                                       : !tm && a < hi && lo < a + 32;
		if (d)
			l.tag = ~0u;
	}
	if (kind != 3)
		m->infl.clear();
}

//the 32 bytes of a line , through the cache (fill on a miss) ; records the line in the current request
static void line_rd(mdl* m, bool tm, u32 a, u8 out[32])
{
	u32 tag = (tm ? 0x80000000u : 0) | a >> 5;
	m->perf[P_TEX_LINES]++;
	mdl_req* r = m->cur_req;
	bool seen = false;
	if (r)
		for (u32 i = 0; i < r->n; i++)
			if (r->line[i] == tag)
			{
				seen = true;
				break;
			}
	u32 set = (a >> 5) % m->tc_sets;
	mdl_line* ln = &m->tc[set * m->c.tex_ways];
	mdl_line* hit = 0;
	mdl_line* vic = ln;
	for (u32 i = 0; i < m->c.tex_ways; i++)
	{
		if (ln[i].tag == tag)
		{
			hit = &ln[i];
			break;
		}
		if (ln[i].tag == ~0u || (vic->tag != ~0u && ln[i].use < vic->use))
			vic = &ln[i];
	}
	if (!hit)
	{
		hit = vic;
		hit->tag = tag;
		//the tmem image is in ddr3 too (TMEM_BASE default)
		if (tm)
			memcpy(hit->d, m->tmem + (a & MDL_TMEM_MASK & ~31u), 32);
		else
			memcpy(hit->d, &m->ram[a & ~31u], 32);
		m->perf[P_TEX_BYTES] += 32;
		m->perf[P_DDR_RD] += 32;
		m->perf[P_TEX_MISS]++;
		if (r && !seen && r->n < MDL_REQ_LINES)
		{
			r->line[r->n++] = tag;
			r->nmiss++;
			//misses first in the list : line[0 .. nmiss) , reordered below
			u32 t = r->line[r->n - 1];
			r->line[r->n - 1] = r->line[r->nmiss - 1];
			r->line[r->nmiss - 1] = t;
		}
	}
	else if (r && !seen && r->n < MDL_REQ_LINES)
		r->line[r->n++] = tag;
	hit->use = ++m->tc_use;
	memcpy(out, hit->d, 32);
}

//texel decode (tex_dec.cpp's formats) , out of guest order line bytes

static INLINE void put(u8* o, u32 r, u32 g, u32 b, u32 a)
{
	o[0] = (u8)r;
	o[1] = (u8)g;
	o[2] = (u8)b;
	o[3] = (u8)a;
}

static INLINE u32 x4(u32 v)
{
	return v * 17;
}
static INLINE u32 x5(u32 v)
{
	return (v << 3) | (v >> 2);
}
static INLINE u32 x6(u32 v)
{
	return (v << 2) | (v >> 4);
}
static INLINE u32 x3(u32 v)
{
	return (v << 5) | (v << 2) | (v >> 1);
}

static INLINE void c565(u8* o, u32 v)
{
	put(o, x5(v >> 11), x6((v >> 5) & 63), x5(v & 31), 255);
}

static INLINE void c5a3(u8* o, u32 v)
{
	if (v & 0x8000)
		put(o, x5((v >> 10) & 31), x5((v >> 5) & 31), x5(v & 31), 255);
	else
		put(o, x4((v >> 8) & 15), x4((v >> 4) & 15), x4(v & 15), x3((v >> 12) & 7));
}

//palette entry idx (palette ram : tmem at fill time ; tmem doesn't change inside a segment)
static void ctlut(const mdl* m, u8* o, u32 fmt, u32 tlut, u32 idx)
{
	u32 a = (tlut + idx * 2) & MDL_TMEM_MASK;
	u32 v = (u32)m->tmem[a] << 8 | m->tmem[(a + 1) & MDL_TMEM_MASK];
	if (fmt == 1)
		c565(o, v);
	else if (fmt == 2)
		c5a3(o, v);
	else
		put(o, v & 255, v & 255, v & 255, v >> 8);
}

static INLINE u32 hw16(const u8* d, u32 n)
{
	return (u32)d[n * 2] << 8 | d[n * 2 + 1];
}

//texel (x , y) of level l (in range) -> r g b a
static void fetch(mdl* m, const mdl_map* mp, u32 l, u32 x, u32 y, u8 o[4])
{
	const mdl_lvl* v = &mp->l[l];
	if (!v->ok)
	{
		put(o, 0, 0, 0, 0);
		return;
	}
	u32 f = mp->fmt, wl = blk_wl(f), hl = blk_hl(f);
	//x y 10 bits , 16 bit block index , 23 bit offset in the texture . a 2^n size needs a shift , no product
	x = cutu(x, 10);
	y = cutu(y, 10);
	u32 bpr = (v->w + (1 << wl) - 1) >> wl;
	u32 blk = cutu((bpr & (bpr - 1) ? (u32)mul(MU_TEX, y >> hl, -8, bpr, -9) : (y >> hl) * bpr) + (x >> wl), 16);
	u32 bx = x & ((1 << wl) - 1), by = y & ((1 << hl) - 1);
	u32 n = by << wl | bx;
	u8 d[32], d2[32];
	if (!mp->tmem)
	{
		u32 a = (v->a + blk * (f == TF_RGBA8 ? 64 : 32)) & MDL_PA_MASK;
		line_rd(m, false, a, d);
		if (f == TF_RGBA8)
			line_rd(m, false, a + 32, d2);
	}
	else
	{
		line_rd(m, true, (v->a + blk * 32) & MDL_TMEM_MASK, d);
		if (f == TF_RGBA8)
			line_rd(m, true, (v->b + blk * 32) & MDL_TMEM_MASK, d2);
	}
	u32 t;
	switch (f)
	{
	case TF_I4:
		t = x4((d[n >> 1] >> ((n & 1) ? 0 : 4)) & 15);
		put(o, t, t, t, t);
		break;
	case TF_I8:
		t = d[n];
		put(o, t, t, t, t);
		break;
	case TF_IA4:
		t = d[n];
		put(o, x4(t & 15), x4(t & 15), x4(t & 15), x4(t >> 4));
		break;
	case TF_IA8:
		t = hw16(d, n);
		put(o, t & 255, t & 255, t & 255, t >> 8);
		break;
	case TF_RGB565:
		c565(o, hw16(d, n));
		break;
	case TF_RGB5A3:
		c5a3(o, hw16(d, n));
		break;
	case TF_RGBA8: {
		u32 ar = hw16(d, n), gb = hw16(d2, n);
		put(o, ar & 255, gb >> 8, gb & 255, ar >> 8);
		break;
	}
	case TF_CI4:
		ctlut(m, o, mp->tlut_fmt, mp->tlut, (d[n >> 1] >> ((n & 1) ? 0 : 4)) & 15);
		break;
	case TF_CI8:
		ctlut(m, o, mp->tlut_fmt, mp->tlut, d[n]);
		break;
	case TF_CI14X2:
		ctlut(m, o, mp->tlut_fmt, mp->tlut, hw16(d, n) & 0x3FFF);
		break;
	case TF_CMPR: {
		//sub block (tl tr bl br) of 8 bytes : 2 rgb565 colours , a row byte per texel row
		const u8* s = d + ((by >> 2) * 2 + (bx >> 2)) * 8;
		u32 c0 = (u32)s[0] << 8 | s[1], c1 = (u32)s[2] << 8 | s[3];
		u32 idx = (s[4 + (by & 3)] >> (6 - (bx & 3) * 2)) & 3;
		u8 p0[4], p1[4];
		c565(p0, c0);
		c565(p1, c1);
		if (idx < 2)
		{
			memcpy(o, idx ? p1 : p0, 4);
			break;
		}
		for (u32 c = 0; c < 3; c++)
		{
			u32 a = p0[c], b = p1[c];
			if (c0 > c1)
				o[c] = (u8)(idx == 2 ? (5 * a + 3 * b) >> 3 : (3 * a + 5 * b) >> 3);
			else
				o[c] = (u8)((a + b) / 2);
		}
		o[3] = idx == 2 || c0 > c1 ? 255 : 0;
		break;
	}
	default:
		put(o, 0, 0, 0, 0);
		break;
	}
}

//lod (tex.cpp quad_lod) , 1/32 , biased : the largest |ds| / |dt| , its leading one and the 5 bits under it (a priority
//encoder and a shift , no multiplier) . differences 26 bits signed , rho saturated at 2^21 (past every level w/ any bias) ,
//the biased lod saturated to -1 .. 320 , 10 bits signed (a 0 rho is as a 1 : under 0 w/ any bias) . BP_FIELD_MODE
//bit 0 : the second difference >> 1
static INLINE u32 rho1(s32 a, s32 b, u32 sh = 0)
{
	s32 d = cuts(a - b, 26);
	u32 r = (u32)(d < 0 ? ~d : d) >> sh;
	return r >> 21 ? 1 << 21 : r;
}

static s32 quad_lod(const mdl_map* mp, const s32 st[4][2])
{
	u32 a = mp->diag ? 3 : 1, b = mp->diag ? 1 : 0, r = 0;
	for (u32 k = 0; k < 2; k++)
	{
		u32 d0 = rho1(st[a][k], st[0][k]), d1 = rho1(st[2][k], st[b][k], mp->field);
		r = d0 > r ? d0 : r;
		r = d1 > r ? d1 : r;
	}
	r = r ? r : 1;
	s32 e = 31 - __builtin_clz(r);
	return mdl_clampi((e - GX_TC_FRAC - 1) * 32 + (s32)(((u64)r << 5) >> e) + mp->bias, -1, 320);
}

//a texel index , 11 bits : signed and saturated to clamp , and w/ n - 1 (any size , measured) for repeat and mirror
//(mirror : flipped when i & n)
static INLINE u32 wrap(s32 i, u32 n, u32 mode)
{
	u32 u = cutu((u32)i, 11);
	if (mode == 1)
		return u & (n - 1);
	if (mode == 2)
		return (u & n ? ~u : u) & (n - 1);
	i = mdl_clampi(i, -1024, 1023);
	return i < 0 ? 0 : (u32)i >= n ? n - 1
	                               : (u32)i;
}

//the second texel of a linear pair from the first (a = wrap(i , n , mode)) : + 1 , 0 after n - 1 (repeat) , - 1 down to
//0 where mirror flipped , n - 1 stays (mirror , our choice) ; clamp : i + 1 before the saturation
static INLINE u32 wrap1(s32 i, u32 a, u32 n, u32 mode)
{
	if (mode == 1)
		return a == n - 1 ? 0 : a + 1;
	if (mode == 2)
		return cutu((u32)i, 11) & n ? (a ? a - 1 : 0) : a == n - 1 ? a
		                                                           : a + 1;
	return wrap(i + 1, n, mode);
}

//linear : level 0 coordinate (s17.6 , 24 bits signed , the filter doesn't see the lowest bit of s17.7) -> level l's first
//texel , 6 bit weight of the second ; the same at l + 1 blended w/ l (mirrored halves : halved after the mirroring)
#define TX_FRAC (GX_TC_FRAC - 1)
static INLINE s32 lin_pos(s32 s, u32 l)
{
	return (s >> l) - 32;
}
static INLINE s32 lin_next(s32 s, u32 l, u32 n, u32 mode)
{
	s32 i = s >> (l + TX_FRAC);
	if (mode == 2 && cutu((u32)i, 11) & n)
		return -((32 - lin_pos(s, l)) >> 1);
	return lin_pos(s, l + 1);
}

//a + ((b - a) f >> n) , f n bits : one 9x6 product , 8 bit adder
static INLINE u32 lerp(u32 a, u32 b, u32 f, u32 n)
{
	return cutu(a + (u32)(cuts((s32)mul(MU_TEX, (s32)(b - a), 9, f, -(s32)n), n + 8) >> n), 8);
}

//one filtered texel at level l0 + k (s , t level 0 coords , s17.6)
static void texel(mdl* m, const mdl_map* mp, u32 l0, u32 k, s32 s, s32 t, bool lin, u32 out[4])
{
	u32 l = l0 + k, w = mp->l[l].w, h = mp->l[l].h;
	u8 p[4][4];
	if (!lin)
	{
		fetch(m, mp, l, wrap(s >> (l + TX_FRAC), w, mp->wrap_s), wrap(t >> (l + TX_FRAC), h, mp->wrap_t), p[0]);
		for (u32 c = 0; c < 4; c++)
			out[c] = p[0][c];
		return;
	}
	s32 u = k ? lin_next(s, l0, mp->l[l0].w, mp->wrap_s) : lin_pos(s, l);
	s32 v = k ? lin_next(t, l0, mp->l[l0].h, mp->wrap_t) : lin_pos(t, l);
	u32 fu = u & 63, fv = v & 63;
	u32 x0 = wrap(u >> 6, w, mp->wrap_s), x1 = wrap1(u >> 6, x0, w, mp->wrap_s);
	u32 y0 = wrap(v >> 6, h, mp->wrap_t), y1 = wrap1(v >> 6, y0, h, mp->wrap_t);
	fetch(m, mp, l, x0, y0, p[0]);
	fetch(m, mp, l, x1, y0, p[1]);
	fetch(m, mp, l, x0, y1, p[2]);
	fetch(m, mp, l, x1, y1, p[3]);
	for (u32 c = 0; c < 4; c++)
		out[c] = lerp(lerp(p[0][c], p[1][c], fu, 6), lerp(p[2][c], p[3][c], fu, 6), fv, 6);
}

void mdl_tex_sample(mdl* m, const mdl_map* mp, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	m->perf[P_TEX_REQ]++;
	if (!mp->ok)
	{
		m->cov[C_TEX_BADFMT]++;
		memset(out, 0, 16);
		return;
	}
	//filter from the biased lod , levels from the clamped one (tex.cpp pick)
	s32 lod = quad_lod(mp, st);
	bool lin = lod < 0 ? mp->mag != 0 : (mp->min & 4) != 0;
	//min then max (max wins when min > max)
	if (lod < mp->minlod * 2)
		lod = mp->minlod * 2;
	if (lod > mp->maxlod * 2)
		lod = mp->maxlod * 2;
	u32 l0 = 0, l1 = 0, f = 0, mip = mp->min & 3, top = mp->nlev - 1;
	if (mip && lod > 0)
	{
		if (mip == 1)
		{
			l0 = (u32)(lod + 16) >> 5;
			if (l0 > top)
				l0 = top;
		}
		else
		{
			l0 = (u32)lod >> 5;
			f = lod & 31;
			if (l0 >= top)
			{
				l0 = top;
				f = 0;
			}
			l1 = l0 + 1;
		}
	}
	u64* cv = m->cov;
	cv[C_TFMT + mp->fmt]++;
	cv[mp->tmem ? C_TEX_TMEM : C_TEX_RAM]++;
	cv[lin ? C_TEX_LIN : C_TEX_NEAR]++;
	cv[C_TEX_TRI] += f != 0;
	cv[C_TEX_MIPN] += mip == 1 && l0 > 0;
	for (u32 k = 0; k < 2; k++)
	{
		u32 wm = k ? mp->wrap_t : mp->wrap_s, sz = k ? mp->l[0].h : mp->l[0].w;
		cv[wm == 1 ? C_TEX_REPEAT : wm == 2 ? C_TEX_MIRROR
		                                    : C_TEX_CLAMP]++;
		cv[C_TEX_NPOT] += (wm == 1 || wm == 2) && (sz & (sz - 1));
	}
	if (fmt_ci(mp->fmt))
		cv[C_TLUT + (mp->tlut_fmt < 3 ? mp->tlut_fmt : 2)]++;
	cv[C_TEX_BADLVL] += !mp->l[l0].ok || (f && !mp->l[l1].ok);
	for (u32 i = 0; i < 4; i++)
	{
		if (!(mask & (1 << i)))
			continue;
		u32 a[4];
		texel(m, mp, l0, 0, st[i][0] >> 1, st[i][1] >> 1, lin, a);
		if (f)
		{
			u32 b[4];
			texel(m, mp, l0, 1, st[i][0] >> 1, st[i][1] >> 1, lin, b);
			for (u32 c = 0; c < 4; c++)
				a[c] = lerp(a[c], b[c], f, 5);
		}
		for (u32 c = 0; c < 4; c++)
			out[i][c] = (u8)a[c];
	}
}

//queue timing for the requests of one quad (m->qreq , in tev call order) . t_front : when the tsp front end has the
//quad's coordinates . a request takes a queue slot (free when the request D back was consumed) , its missing
//lines go to memory at once (the lookahead walker sees the whole queue) through tex_out fill slots and the port ;
//dependent requests (indirect offsets) wait for the quad's indirect texels . returns when all texels are there
double mdl_tex_time(mdl* m, double t_front, double* t_issue)
{
	double ready = t_front + m->c.tex_hit, t = t_front, ind = t_front;
	m->rq_last.clear();
	u32 D = (u32)m->rq_c.size();
	for (mdl_req& r : m->qreq)
	{
		//queue slot
		double slot = m->rq_c[m->rq_i];
		if (slot > t)
			t = slot;
		double tr = t;
		if (r.dep && ind > tr)
		{
			tr = ind;
			m->perf[P_TEX_DEP]++;
		}
		double rr = tr + m->c.tex_hit;
		for (u32 i = 0; i < r.n; i++)
		{
			u32 ln = r.line[i];
			double lr = -1;
			for (auto& f : m->infl)
				if (f.first == ln)
				{
					lr = f.second;
					break;
				}
			if (i < r.nmiss && lr < 0)
			{
				//a fill : the earliest free slot , then the port
				u32 k = 0;
				for (u32 j = 1; j < m->out_t.size(); j++)
					if (m->out_t[j] < m->out_t[k])
						k = j;
				double is = tr > m->out_t[k] ? tr : m->out_t[k];
				if (is > tr + 1)
					m->perf[P_TEX_PREFETCH]++;
				double dn = is + m->c.ddr_lat;
				if (dn < m->port_t)
					dn = m->port_t;
				dn += m->c.ddr_line;
				m->port_t = dn;
				m->out_t[k] = dn;
				lr = dn;
				if (m->infl.size() > 256)
					m->infl.erase(m->infl.begin(), m->infl.begin() + 128);
				m->infl.push_back(std::make_pair(ln, dn));
			}
			if (lr > rr)
				rr = lr;
		}
		if (r.ind && rr > ind)
			ind = rr;
		if (rr > ready)
			ready = rr;
		m->rq_last.push_back(m->rq_i);//its consume time is set by the tsp
		m->rq_i = (m->rq_i + 1) % D;
	}
	*t_issue = t;
	return ready;
}
