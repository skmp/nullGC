//triangle setup , tile binning , the per pixel fixed point model (the spec is in setup.h)
#include "setup.h"
#include "rcp.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/xf/xf_fp.h"
#include <stddef.h>

static_assert(offsetof(gx_prim, z) == GX_PRIM_W_Z * 4 && offsetof(gx_prim, c) == GX_PRIM_W_C * 4 && offsetof(gx_prim, tk) == GX_PRIM_W_TK * 4 && offsetof(gx_prim, t) == GX_PRIM_W_T * 4 && GX_PRIM_WORDS == 192, "gx_prim layout (common.wgsl)");

//rcp.h , fitted to a wii's 1/w and 1/area (253440 probes , entry 26's slope can be 255 or 256)
const u16 gx_rcp_tab[64][2] = {
	{ 32766, 504 },
	{ 32262, 488 },
	{ 31774, 475 },
	{ 31299, 460 },
	{ 30839, 447 },
	{ 30392, 434 },
	{ 29958, 422 },
	{ 29536, 410 },
	{ 29126, 398 },
	{ 28728, 390 },
	{ 28338, 377 },
	{ 27961, 368 },
	{ 27593, 358 },
	{ 27235, 350 },
	{ 26885, 340 },
	{ 26545, 332 },
	{ 26213, 324 },
	{ 25889, 314 },
	{ 25575, 310 },
	{ 25265, 300 },
	{ 24965, 293 },
	{ 24672, 288 },
	{ 24384, 280 },
	{ 24104, 273 },
	{ 23831, 269 },
	{ 23562, 262 },
	{ 23300, 256 },
	{ 23044, 250 },
	{ 22794, 245 },
	{ 22549, 239 },
	{ 22310, 236 },
	{ 22074, 230 },
	{ 21844, 224 },
	{ 21620, 221 },
	{ 21399, 216 },
	{ 21183, 212 },
	{ 20971, 209 },
	{ 20762, 202 },
	{ 20560, 200 },
	{ 20360, 196 },
	{ 20164, 192 },
	{ 19972, 188 },
	{ 19784, 185 },
	{ 19599, 181 },
	{ 19418, 179 },
	{ 19239, 175 },
	{ 19064, 172 },
	{ 18892, 168 },
	{ 18724, 167 },
	{ 18557, 162 },
	{ 18395, 159 },
	{ 18236, 159 },
	{ 18077, 153 },
	{ 17924, 152 },
	{ 17772, 150 },
	{ 17622, 146 },
	{ 17476, 145 },
	{ 17331, 143 },
	{ 17188, 139 },
	{ 17049, 137 },
	{ 16912, 136 },
	{ 16776, 132 },
	{ 16644, 132 },
	{ 16512, 128 },
};

void gx_rs_setup(gx_rs* rs, const gx_snap* st)
{
	const u32* bp = st->bp;
	rs->ofs_x = (s32)(bp[BP_SCISSOR_OFS] & 0x3FF) * 2;
	rs->ofs_y = (s32)((bp[BP_SCISSOR_OFS] >> 10) & 0x3FF) * 2;
	rs->sc_y0 = (s32)(bp[BP_SCISSOR_TL] & 0x7FF) - rs->ofs_y;
	rs->sc_x0 = (s32)((bp[BP_SCISSOR_TL] >> 12) & 0x7FF) - rs->ofs_x;
	rs->sc_y1 = (s32)(bp[BP_SCISSOR_BR] & 0x7FF) - rs->ofs_y;
	rs->sc_x1 = (s32)((bp[BP_SCISSOR_BR] >> 12) & 0x7FF) - rs->ofs_x;
	if (rs->sc_x0 < 0)
		rs->sc_x0 = 0;
	if (rs->sc_y0 < 0)
		rs->sc_y0 = 0;
	if (rs->sc_x1 > GX_EFB_W - 1)
		rs->sc_x1 = GX_EFB_W - 1;
	if (rs->sc_y1 > GX_EFB_H - 1)
		rs->sc_y1 = GX_EFB_H - 1;
	rs->ntex = bp[BP_GENMODE] & 15;
	if (rs->ntex > 8)
		rs->ntex = 8;
	rs->ncol = (bp[BP_GENMODE] >> 4) & 7;
	if (rs->ncol > 2)
		rs->ncol = 2;
	for (u32 i = 0; i < 8; i++)
	{
		rs->tcs[i][0] = (bp[BP_TC_SCALE + i * 2] & 0xFFFF) + 1;
		rs->tcs[i][1] = (bp[BP_TC_SCALE + i * 2 + 1] & 0xFFFF) + 1;
	}
}

//v >> n , floor , n < 0 : v << -n
static INLINE s64 shr(s64 v, s32 n)
{
	return n >= 0 ? v >> n : (s64)((u64)v << -n);
}

//floor(v / 12) , v >= -12 * 1024
static INLINE s32 fdiv12(s32 v)
{
	return (s32)((u32)(v + 12 * 1024) / 12) - 1024;
}

static INLINE u32 bits64(u64 v)
{
	return v ? 64 - (u32)__builtin_clzll(v) : 0;
}

static INLINE u32 fbits(f32 v)
{
	u32 b;
	memcpy(&b, &v, 4);
	return b;
}

//floor(v) clamped to 0 .. m , nan : 0
static INLINE s32 qint(f32 v, s32 m)
{
	return v >= (f32)m ? m : v > 0 ? (s32)v
	                               : 0;
}

//the triangle's plane weights
struct su_tri
{
	s32 x0, y0;//v0 , su
	s32 ex;
	s64 w[4];//w(y2 - y0) w(y0 - y1) w(x0 - x2) w(x1 - x0)
	s32 qx, qy;//the first quad , su pixels
};

static INLINE void pl_put(u32 o[2], u64 v)
{
	o[0] = (u32)v;
	o[1] = (u32)(v >> 32);
}

//the plane of q (z : floor 1/2 of the constant from the 2^-15 slopes , tc : anchored at the quad's even pixel)
static void plane(const su_tri* t, const s32 q[3], bool tc, gx_pl* o)
{
	s64 d1 = q[1] - q[0], d2 = q[2] - q[0];
	u64 sx = (u64)shr(d1 * t->w[0] + d2 * t->w[1], t->ex - 5), sy = (u64)shr(d1 * t->w[2] + d2 * t->w[3], t->ex - 5);
	u64 b = ((u64)(s64)q[0] << 15) + ((0 - (sx * (u64)(s64)t->x0 + sy * (u64)(s64)t->y0)) & ~(u64)0x3FFF);
	u32 cx = (u32)(tc ? 12 * (t->qx & ~1) + 6 : 12 * (t->qx | 1)), cy = (u32)(tc ? 12 * (t->qy & ~1) + 6 : 12 * (t->qy | 1));
	pl_put(o->k, b + sx * cx + sy * cy);
	pl_put(o->sx, sx);
	pl_put(o->sy, sy);
}

//a color's , the constant from 2^-31 slopes : 2^16 times the 2^-15 one + the rest
static void plane_c(const su_tri* t, const s32 q[3], gx_plc* o)
{
	s64 d1 = q[1] - q[0], d2 = q[2] - q[0];
	s64 fx = shr(d1 * t->w[0] + d2 * t->w[1], t->ex - 21), fy = shr(d1 * t->w[2] + d2 * t->w[3], t->ex - 21);
	u32 sx = (u32)(fx >> 16), sy = (u32)(fy >> 16);
	s64 r = ((fx & 0xFFFF) * t->x0 + (fy & 0xFFFF) * t->y0 + 0xFFFF) >> 16;
	u32 b = ((u32)q[0] << 15) + ((0 - (sx * (u32)t->x0 + sy * (u32)t->y0 + (u32)r)) & ~0x3FFFu);
	o->k = (s32)(b + sx * (u32)(12 * (t->qx | 1)) + sy * (u32)(12 * (t->qy | 1)));
	o->sx = (s32)sx;
	o->sy = (s32)sy;
}

//a finite f32 as m 2^e , m 24 bits (0 for 0 , nan)
struct su_f
{
	bool s;
	u32 m;
	s32 e;
};
static INLINE su_f fdec(f32 v)
{
	u32 b = fbits(v), x = b >> 23 & 0xFF;
	su_f r = { (b >> 31) != 0, (b & 0x7FFFFF) | 0x800000, (s32)x - 150 };
	if (!x || (x == 255 && b << 9))
	{
		r.s = false;
		r.m = 0;
	}
	return r;
}

//|s| cut to 2^-20 , or to its 24 bits from 16 up : the integer * 2^(*k - 20) , 0 for a nan
static INLINE u32 tc_fix(const su_f* s, s32* k)
{
	*k = s->e + 20;
	if (*k > 0)
		return s->m;
	u32 t = *k <= -24 ? 0 : s->m >> -*k;
	*k = 0;
	return t;
}
//v << n mod 2^64
static INLINE u64 shlw(u64 v, s32 n)
{
	return n < 64 ? v << n : 0;
}

//floor(log2) of v 2^e texels once it wrapped to +-2^17 (which counts as 16)
static INLINE s32 tc_log(u64 v, s32 e)
{
	s32 b = (s32)bits64(v) - 1 + e;
	if (b < 17 || !v)
		return v ? b : -1000;
	if (e >= 18)
		return -1000;
	v <<= 46 + e;
	b = (s32)bits64(v >> 63 ? 0 - v : v) - 47;
	return b > 16 ? 16 : b;
}
//fraction bits of a coordinate whose largest |texel| has floor(log2) m , 7 at least
static INLINE s32 tc_k(s32 m)
{
	return m <= 9 ? 14 : 23 - m;
}

//24 bits + sign unless the + 1 of a ones' complement is far over the largest s it's scaled for (s past 2^23 , very different q)
static INLINE s32 tc_sat26(s64 v)
{
	const s64 l = 1 << 25;
	return (s32)(v < -l ? -l : v > l - 1 ? l - 1
	                                     : v);
}

//s (texels / n) of the 3 vertices -> plane integers , returns the shift's K : from 65536 texels up one more , the pixels
//get half the coordinate
static u32 tc_aff(const f32 v[3], u32 n, s32 o[3])
{
	su_f s[3];
	s32 m = -1000;
	for (u32 i = 0; i < 3; i++)
	{
		s[i] = fdec(v[i]);
		s32 b = tc_log((u64)s[i].m * n, s[i].e);
		m = b > m ? b : m;
	}
	s32 k = tc_k(m), hi = k + 2 < 15 ? k + 2 : 15;
	for (u32 i = 0; i < 3; i++)
	{
		//2^-20 texels , 18 integer bits stay
		s32 e;
		u64 t = tc_fix(&s[i], &e);
		s64 p = (s64)(shlw(s[i].s && t ? 0 - (t + 1) * n : t * n, e) << 26) >> 26;
		o[i] = tc_sat26(((p >> (20 - hi)) - (p > 0)) >> (hi - k));
	}
	return (u32)(k + (m == 16));
}

//the same for s 2^-e iw (iw > 0)
static u32 tc_prj(const f32 v[3], s32 e, const su_f iw[3], u32 n, s32 o[3])
{
	su_f s[3];
	s32 m = -1000;
	for (u32 i = 0; i < 3; i++)
	{
		s[i] = fdec(v[i]);
		s[i].e -= e;
		//24 + 24 + 17 bits
		s32 b = tc_log(((u64)s[i].m * iw[i].m >> 1) * n, s[i].e + iw[i].e + 1);
		m = b > m ? b : m;
	}
	s32 k = tc_k(m), hi = k + 6 < 19 ? k + 6 : 19;
	for (u32 i = 0; i < 3; i++)
	{
		//(t 2^-20) iw cut to 24 bits , then to 2^-28
		s32 e;
		u64 t = (u64)(tc_fix(&s[i], &e) + s[i].s) * iw[i].m;
		e += iw[i].e + 8;
		u32 b = bits64(t);
		if (b > 24)
		{
			t >>= b - 24;
			e += (s32)b - 24;
		}
		t = e <= -64 ? 0 : e < 0 ? t >> -e
		                         : shlw(t, e);
		s64 p = (s64)((t && s[i].s ? 0 - (t + 1) * n : t * n) << 18) >> 18;
		o[i] = tc_sat26(((p >> (28 - hi)) - (p >= 0)) >> (hi - k));
	}
	return (u32)(k + (m == 16));
}

static INLINE bool f_ok(f32 v)
{
	u32 x = fbits(v) >> 23 & 0xFF;
	return x != 0 && x != 255;
}

//max(m , the k of 2^k >= |v|)
static INLINE s32 fmaxe(su_f v, s32 m)
{
	s32 b = v.e + (v.m > 0x800000 ? 24 : 23);
	return v.m && b > m ? b : m;
}

static void tc_setup(const gx_rs* rs, const gx_tri* t, const su_tri* su, u32 i, gx_prim* p)
{
	const gx_svtx* v = t->v;
	f32 st[2][3], w[3], q[3];
	//nothing usable : 0
	bool z = true;
	for (u32 k = 0; k < 3; k++)
	{
		st[0][k] = v[k].tex[i][0];
		st[1][k] = v[k].tex[i][1];
		q[k] = v[k].tex[i][2];
		w[k] = v[k].w;
		z = z && !(fdec(st[0][k]).m | fdec(st[1][k]).m);
	}
	s32 o[3];
	bool aff = q[0] == q[1] && q[0] == q[2] && w[0] == w[1] && w[0] == w[2];
	su_f f[3];
	s32 eq = -1000;
	if (!aff)
	{
		//s t q scaled so that the largest |q| is in (0.5 , 1] (q 1 : as they are) , then 1/w for the largest |q / w|
		su_f g[3];
		s32 m = -1000;
		for (u32 k = 0; k < 3; k++)
			eq = fmaxe(fdec(q[k]), eq);
		for (u32 k = 0; k < 3; k++)
		{
			f32 iw = xf_rcp(w[k]);
			f[k] = fdec(iw);
			g[k] = q[k] == 1.0f ? f[k] : fdec(xf_mul(iw, q[k]));
			g[k].e -= eq;
			m = fmaxe(g[k], m);
		}
		z = m == -1000;
		for (u32 k = 0; k < 3; k++)
		{
			f[k].e -= m;
			g[k].e -= m;
			u32 a = !g[k].m || g[k].e < -55 ? 0 : g[k].e < -24 ? g[k].m >> (-24 - g[k].e)
			                                                   : g[k].m << (g[k].e + 24);
			o[k] = g[k].s ? -(s32)a : (s32)a;
		}
	}
	else if (!f_ok(q[0]))
		z = true;
	if (z)
	{
		p->flags |= GX_PF_TC0 << i;
		return;
	}
	if (aff)
		p->flags |= GX_PF_TCA << i;
	else
		plane(su, o, true, &p->t[i][2]);
	for (u32 j = 0; j < 2; j++)
	{
		if (aff && q[0] != 1.0f)
			for (u32 k = 0; k < 3; k++)
				st[j][k] = xf_mul(st[j][k], xf_rcp(q[0]));
		u32 k = aff ? tc_aff(st[j], rs->tcs[i][j], o) : tc_prj(st[j], eq, f, rs->tcs[i][j], o);
		p->tk[j] |= k << (i * 4);
		plane(su, o, true, &p->t[i][j]);
	}
}

bool gx_prim_setup(const gx_rs* rs, const gx_tri* t, gx_prim* p)
{
	const gx_svtx* v = t->v;
	s32 x[3] = { v[0].x, v[1].x, v[2].x }, y[3] = { v[0].y, v[1].y, v[2].y };
	s32 area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
	if (area == 0)
		return false;
	s32 mx0 = x[0], mx1 = x[0], my0 = y[0], my1 = y[0];
	for (u32 k = 1; k < 3; k++)
	{
		mx0 = x[k] < mx0 ? x[k] : mx0;
		mx1 = x[k] > mx1 ? x[k] : mx1;
		my0 = y[k] < my0 ? y[k] : my0;
		my1 = y[k] > my1 ? y[k] : my1;
	}
	//pixels whose sample (px * 12 + 6) can be in [min , max]
	s32 px0 = fdiv12(mx0 + 5) - rs->ofs_x, px1 = fdiv12(mx1 - 6) - rs->ofs_x;
	s32 py0 = fdiv12(my0 + 5) - rs->ofs_y, py1 = fdiv12(my1 - 6) - rs->ofs_y;
	p->x0 = px0 > rs->sc_x0 ? px0 : rs->sc_x0;
	p->y0 = py0 > rs->sc_y0 ? py0 : rs->sc_y0;
	p->x1 = px1 < rs->sc_x1 ? px1 : rs->sc_x1;
	p->y1 = py1 < rs->sc_y1 ? py1 : rs->sc_y1;
	if (p->x0 > p->x1 || p->y0 > p->y1)
		return false;
	//planes : the original order
	su_tri su;
	u32 a = (u32)(area < 0 ? -area : area);
	su.x0 = x[0];
	su.y0 = y[0];
	su.ex = 31 - __builtin_clz(a);
	s64 m = gx_rcp_su(su.ex > 24 ? a >> (su.ex - 24) : a << (24 - su.ex));
	m = area < 0 ? -m : m;
	su.w[0] = ((y[2] - y[0]) * m) >> 15;
	su.w[1] = ((y[0] - y[1]) * m) >> 15;
	su.w[2] = ((x[0] - x[2]) * m) >> 15;
	su.w[3] = ((x[1] - x[0]) * m) >> 15;
	su.qx = (p->x0 & ~1) + rs->ofs_x;
	su.qy = (p->y0 & ~1) + rs->ofs_y;
	//edges : clockwise (y down)
	if (area < 0)
	{
		s32 s = x[1];
		x[1] = x[2];
		x[2] = s;
		s = y[1];
		y[1] = y[2];
		y[2] = s;
	}
	s32 rx = (p->x0 + rs->ofs_x) * GX_SU_ONE + GX_SU_HALF, ry = (p->y0 + rs->ofs_y) * GX_SU_ONE + GX_SU_HALF;
	p->bias = 0;
	for (u32 k = 0; k < 3; k++)
	{
		u32 a = (k + 1) % 3, b = (k + 2) % 3;
		s32 dx = x[b] - x[a], dy = y[b] - y[a];
		p->e[k] = (s32)((s64)dx * (ry - y[a]) - (s64)dy * (rx - x[a]));
		p->dx[k] = -dy * GX_SU_ONE;
		p->dy[k] = dx * GX_SU_ONE;
		if (!(dy < 0 || (dy == 0 && dx > 0)))
			p->bias |= 1 << k;
	}
	p->st = 0;
	p->flags = rs->ntex | rs->ncol << GX_PF_NCOL_SH;
	s32 q[3];
	for (u32 k = 0; k < 3; k++)
		q[k] = qint(v[k].z, 0xFFFFFF);
	plane(&su, q, false, &p->z);
	memset(p->c, 0, sizeof(p->c));
	for (u32 c = 0; c < rs->ncol; c++)
		for (u32 j = 0; j < 4; j++)
		{
			for (u32 k = 0; k < 3; k++)
				q[k] = qint(v[k].clr[c][j], 255);
			plane_c(&su, q, &p->c[c][j]);
		}
	p->tk[0] = p->tk[1] = 0;
	memset(p->t, 0, sizeof(p->t));
	for (u32 i = 0; i < rs->ntex; i++)
		tc_setup(rs, t, &su, i, p);
	return true;
}

void gx_bins_init(gx_bins* b)
{
	memset(b, 0, sizeof(*b));
}

void gx_bins_free(gx_bins* b)
{
	free(b->idx);
	gx_bins_init(b);
}

bool gx_bin(gx_bins* b, const gx_prim* p, u32 n)
{
	memset(b->count, 0, sizeof(b->count));
	b->lo = GX_TILES;
	b->hi = 0;
	u32 tot = 0;
	for (u32 i = 0; i < n; i++)
		for (s32 ty = p[i].y0 / GX_TILE; ty <= p[i].y1 / GX_TILE; ty++)
			for (s32 tx = p[i].x0 / GX_TILE; tx <= p[i].x1 / GX_TILE; tx++)
			{
				u32 t = (u32)(ty * GX_TILES_X + tx);
				b->count[t]++;
				b->lo = t < b->lo ? t : b->lo;
				b->hi = t > b->hi ? t : b->hi;
				tot++;
			}
	if (tot > b->cap)
	{
		u32 c = tot + tot / 2 + 1024;
		u32* m = (u32*)realloc(b->idx, c * 4);
		if (!m)
			return false;
		b->idx = m;
		b->cap = c;
	}
	u32 s = 0;
	for (u32 t = 0; t < GX_TILES; t++)
	{
		b->start[t] = s;
		s += b->count[t];
		b->count[t] = 0;
	}
	for (u32 i = 0; i < n; i++)
		for (s32 ty = p[i].y0 / GX_TILE; ty <= p[i].y1 / GX_TILE; ty++)
			for (s32 tx = p[i].x0 / GX_TILE; tx <= p[i].x1 / GX_TILE; tx++)
			{
				u32 t = (u32)(ty * GX_TILES_X + tx);
				b->idx[b->start[t] + b->count[t]++] = i;
			}
	b->n = tot;
	return true;
}

void gx_px_edges(const gx_prim* p, s32 px, s32 py, s32 e[3])
{
	u32 ox = (u32)(px - p->x0), oy = (u32)(py - p->y0);
	for (u32 k = 0; k < 3; k++)
		e[k] = (s32)((u32)p->e[k] + (u32)p->dx[k] * ox + (u32)p->dy[k] * oy);
}

//the quad of pixel (px , py) from the first one
#define PL_QX(p, px) (((px) >> 1) - ((p)->x0 >> 1))
#define PL_QY(p, py) (((py) >> 1) - ((p)->y0 >> 1))

static s64 pl_at(const gx_pl* l, s32 qx, s32 qy)
{
	return (s64)((u64)gx_s64(l->k) + (u64)gx_s64(l->sx) * (u64)(s64)(24 * qx) + (u64)gx_s64(l->sy) * (u64)(s64)(24 * qy));
}

static INLINE s64 addw(s64 a, s64 b)
{
	return (s64)((u64)a + (u64)b);
}

u32 gx_px_z(const gx_prim* p, s32 px, s32 py)
{
	s64 o = gx_pl_ofs(gx_s64(p->z.sx), gx_s64(p->z.sy), GX_PL_Z, (px & 1) | (py & 1) << 1);
	return gx_z_clamp(addw(pl_at(&p->z, PL_QX(p, px), PL_QY(p, py)), o));
}

s32 gx_px_color(const gx_prim* p, u32 c, u32 j, s32 px, s32 py)
{
	const gx_plc* l = &p->c[c][j];
	u32 v = (u32)l->k + (u32)l->sx * (u32)(24 * PL_QX(p, px)) + (u32)l->sy * (u32)(24 * PL_QY(p, py));
	return gx_c_clamp((s32)(v + (u32)gx_pl_ofs(l->sx, l->sy, GX_PL_C, (px & 1) | (py & 1) << 1)));
}

void gx_px_tc(const gx_prim* p, u32 t, s32 px, s32 py, s32 out[2])
{
	out[0] = out[1] = 0;
	if (p->flags & (GX_PF_TC0 << t))
		return;
	s64 v[3];
	for (u32 j = 0; j < 3; j++)
	{
		const gx_pl* l = &p->t[t][j];
		v[j] = addw(pl_at(l, PL_QX(p, px), PL_QY(p, py)), gx_pl_ofs_t(gx_s64(l->sx), gx_s64(l->sy), (px & 1) | (py & 1) << 1));
	}
	u32 r = 0, e = 0;
	bool aff = p->flags & (GX_PF_TCA << t);
	if (!aff)
	{
		if (!v[2])
			return;
		r = gx_tc_rcp(v[2], &e);
	}
	for (u32 j = 0; j < 2; j++)
	{
		u32 k = p->tk[j] >> (t * 4) & 15;
		out[j] = aff ? gx_tc_aff(v[j], k) : gx_tc_mul(v[j], v[2] < 0, r, e, k);
	}
}

//fog
const u32 gx_fog_t[21] = {
	0,
	0x5A82799A,
	0x6BA27E65,
	0x75606374,
	0x7A92BE8B,
	0x7D41D96E,
	0x7E9F0606,
	0x7F4F08AE,
	0x7FA765AD,
	0x7FD3AB29,
	0x7FE9D3A9,
	0x7FF4E959,
	0x7FFA748E,
	0x7FFD3A3F,
	0x7FFE9D1E,
	0x7FFF4E8E,
	0x7FFFA747,
	0x7FFFD3A4,
	0x7FFFE9D2,
	0x7FFFF4E9,
	0x7FFFFA74,
};

#define ZE_LIM ((s64)1 << 48)

//min(v 2^k , 2^48) , k < 0 : v >> -k
static s64 shl_sat(u64 v, s32 k)
{
	if (k < 0)
		return k <= -64 ? 0 : (s64)(v >> -k);
	if (!v)
		return 0;
	if (k > 48 || v > ((u64)ZE_LIM >> k))
		return ZE_LIM;
	return (s64)(v << k);
}

void gx_fog_setup(gx_fog* f, const gx_snap* st)
{
	const u32* bp = st->bp;
	u32 a = bp[BP_FOG0], c = bp[BP_FOG0 + 3];
	f->type = (c >> 21) & 7;
	if (f->type == 1 || f->type == 3)
		f->type = 0;
	f->ortho = (c >> 20) & 1;
	f->as = (a >> 19) & 1;
	f->ae = (a >> 11) & 0xFF;
	f->am = f->ae ? 2048 + (a & 0x7FF) : 0;
	u32 ce = (c >> 11) & 0xFF;
	s64 cv = ce ? shl_sat(2048 + (c & 0x7FF), (s32)ce - 118) : 0;
	f->c = ((c >> 19) & 1) ? -cv : cv;
	f->bmag = (s32)(bp[BP_FOG0 + 1] & 0xFFFFFF);
	f->bsh = bp[BP_FOG0 + 2] & 31;
	f->range = (bp[BP_FOG_RANGE] >> 10) & 1;
	f->center = (s32)(bp[BP_FOG_RANGE] & 0x3FF);
	for (u32 i = 0; i < 10; i++)
		f->k[i] = (bp[BP_FOG_RANGE_K + i / 2] >> ((i & 1) * 12)) & 0xFFF;
	u32 fc = bp[BP_FOG_COLOR];
	f->clr[0] = (fc >> 16) & 255;
	f->clr[1] = (fc >> 8) & 255;
	f->clr[2] = fc & 255;
}

//2^(-x / 2^20) in 1.31
static u32 exp2n(u32 x)
{
	u64 g = 1u << 31;
	for (u32 j = 1; j <= 20; j++)
		if ((x >> (20 - j)) & 1)
			g = (g * gx_fog_t[j]) >> 31;
	return (u32)(g >> (x >> 20));
}

u32 gx_fog_factor(const gx_fog* f, s32 x, s32 ofs_x, u32 z)
{
	s64 ze;
	bool inf = false;
	if (f->ortho)
		ze = shl_sat((u64)f->am * z, (s32)(f->ae + f->bsh) - 142);
	else
	{
		s32 den = f->bmag - (s32)(z >> f->bsh);
		s32 k = (s32)f->ae - 94;
		if (den <= 0)
		{
			ze = ZE_LIM;
			inf = true;
		}
		else if (k < 0)
			ze = shl_sat(f->am / (u32)den, k);
		else
		{
			s32 kk = k < 40 ? k : 40;
			ze = shl_sat(((u64)f->am << kk) / (u32)den, k - kk);
		}
	}
	if (f->as && !inf)
		ze = -ze;
	if (f->range)
	{
		s32 d = x + ofs_x - f->center;
		d = d < 0 ? -d : d;
		u32 i = (u32)d >> 5;
		ze = (ze * (s64)f->k[i > 9 ? 9 : i]) >> 8;
	}
	s64 fv = ze - f->c;
	u32 fr = fv<0 ? 0 : fv>(1 << 20) ? 1 << 20
	                                 : (u32)fv;
	u32 inv = (1 << 20) - fr, xx;
	switch (f->type)
	{
	case 2:
		return (fr * 256 + (1 << 19)) >> 20;
	case 4:
		xx = fr * 8;
		break;
	case 5:
		xx = (u32)(((u64)fr * fr) >> 20) * 8;
		break;
	case 6:
		xx = inv * 8;
		break;
	case 7:
		xx = (u32)(((u64)inv * inv) >> 20) * 8;
		break;
	default:
		return 0;
	}
	u32 r = (exp2n(xx) + (1 << 22)) >> 23;
	return f->type < 6 ? 256 - r : r;
}
