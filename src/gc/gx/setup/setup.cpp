//triangle setup , tile binning , the per pixel fixed point model (the spec is in setup.h)
#include "setup.h"
#include "gc/gx/gx_regs.h"
#include <math.h>
#include <stddef.h>

static_assert(offsetof(gx_prim, tsh) == GX_PRIM_W_TSH * 4 && GX_PRIM_WORDS == 120, "gx_prim layout (common.wgsl)");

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

static INLINE f64 fin(f64 v)
{
	return v == v ? v : 0;
}

static INLINE s32 qround(f64 v, f64 lo, f64 hi, f64 sc)
{
	v = fin(v);
	v = v < lo ? lo : v > hi ? hi
	                         : v;
	return (s32)floor(v * sc + 0.5);
}

bool gx_prim_setup(const gx_rs* rs, const gx_tri* t, gx_prim* p)
{
	s32 x[3], y[3];
	const gx_svtx* v[3] = { &t->v[0], &t->v[1], &t->v[2] };
	for (u32 i = 0; i < 3; i++)
	{
		x[i] = v[i]->x - rs->ofs_x * GX_SU_ONE;
		y[i] = v[i]->y - rs->ofs_y * GX_SU_ONE;
	}
	s64 area = (s64)(x[1] - x[0]) * (y[2] - y[0]) - (s64)(y[1] - y[0]) * (x[2] - x[0]);
	if (area == 0)
		return false;
	if (area < 0)
	{
		const gx_svtx* tv = v[1];
		v[1] = v[2];
		v[2] = tv;
		s32 tx = x[1], ty = y[1];
		x[1] = x[2];
		y[1] = y[2];
		x[2] = tx;
		y[2] = ty;
		area = -area;
	}
	s32 mx0 = x[0], mx1 = x[0], my0 = y[0], my1 = y[0];
	for (u32 k = 1; k < 3; k++)
	{
		mx0 = x[k] < mx0 ? x[k] : mx0;
		mx1 = x[k] > mx1 ? x[k] : mx1;
		my0 = y[k] < my0 ? y[k] : my0;
		my1 = y[k] > my1 ? y[k] : my1;
	}
	//pixels whose center (p * 16 + 8) can be in [min , max]
	s32 px0 = (mx0 - 8 + 15) >> 4, px1 = (mx1 - 8) >> 4;
	s32 py0 = (my0 - 8 + 15) >> 4, py1 = (my1 - 8) >> 4;
	p->x0 = px0 > rs->sc_x0 ? px0 : rs->sc_x0;
	p->y0 = py0 > rs->sc_y0 ? py0 : rs->sc_y0;
	p->x1 = px1 < rs->sc_x1 ? px1 : rs->sc_x1;
	p->y1 = py1 < rs->sc_y1 ? py1 : rs->sc_y1;
	if (p->x0 > p->x1 || p->y0 > p->y1)
		return false;
	s32 rx = p->x0 * GX_SU_ONE + GX_SU_ONE / 2, ry = p->y0 * GX_SU_ONE + GX_SU_ONE / 2;
	p->bias = 0;
	for (u32 k = 0; k < 3; k++)
	{
		u32 a = (k + 1) % 3, b = (k + 2) % 3;
		s32 dx = x[b] - x[a], dy = y[b] - y[a];
		p->e[k] = (s32)(-(s64)dy * (rx - x[a]) + (s64)dx * (ry - y[a]));
		p->dx[k] = -dy * GX_SU_ONE;
		p->dy[k] = dx * GX_SU_ONE;
		if (!(dy < 0 || (dy == 0 && dx > 0)))
			p->bias |= 1 << k;
	}
	p->area = (u32)area;
	p->st = 0;
	p->flags = rs->ntex | rs->ncol << GX_PF_NCOL_SH;
	//perspective weights
	bool lin = false;
	f64 wmin = 0;
	for (u32 k = 0; k < 3; k++)
	{
		f64 w = v[k]->w;
		if (!(w > 0 && w <= 1e38))
			lin = true;
		else if (k == 0 || w < wmin)
			wmin = w;
	}
	for (u32 k = 0; k < 3; k++)
	{
		u32 n = 1;
		if (!lin)
		{
			n = (u32)floor(1073741824.0 * (wmin / (f64)v[k]->w) + 0.5);
			n = n < 1 ? 1 : n;
		}
		p->n[k] = n;
	}
	if (lin)
		p->flags |= GX_PF_LINEAR;
	for (u32 k = 0; k < 3; k++)
		p->z[k] = qround(v[k]->z, -67108864.0, 67108863.0, 16);
	memset(p->c, 0, sizeof(p->c));
	for (u32 c = 0; c < rs->ncol; c++)
		for (u32 j = 0; j < 4; j++)
			for (u32 k = 0; k < 3; k++)
				p->c[c][j][k] = qround(v[k]->clr[c][j], 0, 255, 256);
	memset(p->t, 0, sizeof(p->t));
	p->tsh = 0;
	for (u32 i = 0; i < rs->ntex; i++)
	{
		f64 a[3][3], m = 0, mq = 0;
		for (u32 k = 0; k < 3; k++)
		{
			a[0][k] = fin(v[k]->tex[i][0]) * (f64)rs->tcs[i][0];
			a[1][k] = fin(v[k]->tex[i][1]) * (f64)rs->tcs[i][1];
			a[2][k] = fin(v[k]->tex[i][2]);
			for (u32 j = 0; j < 3; j++)
				m = fabs(a[j][k]) > m ? fabs(a[j][k]) : m;
			mq = fabs(a[2][k]) > mq ? fabs(a[2][k]) : mq;
		}
		if (!(m > 0 && m <= 1e300))
		{
			p->flags |= GX_PF_TC0 << i;
			continue;
		}
		//s , t share exponent es , q has its own (eq) , dsh = eq - es in 0-15
		int ex, exq;
		frexp(m, &ex);
		s32 es = 30 - ex, eq = es, dsh = 0;
		if (mq > 0)
		{
			frexp(mq, &exq);
			dsh = 30 - exq - es;
			dsh = dsh > 15 ? 15 : dsh;
			eq = es + dsh;
		}
		for (u32 k = 0; k < 3; k++)
		{
			p->t[i][0][k] = (s32)floor(ldexp(a[0][k], es) + 0.5);
			p->t[i][1][k] = (s32)floor(ldexp(a[1][k], es) + 0.5);
			p->t[i][2][k] = (s32)floor(ldexp(a[2][k], eq) + 0.5);
		}
		p->tsh |= (u32)dsh << (i * 4);
	}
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

u32 gx_bits64(u64 v)
{
	return v ? 64 - (u32)__builtin_clzll(v) : 0;
}

s32 gx_divs(s64 n, s32 d, s32 lim)
{
	s64 q = n / d;
	if (n % d != 0 && n < 0)
		q--;
	return q < -lim ? -lim : q > lim ? lim
	                                 : (s32)q;
}

u32 gx_px_z(const gx_prim* p, const s32 e[3])
{
	s64 nz = (s64)e[0] * p->z[0] + (s64)e[1] * p->z[1] + (s64)e[2] * p->z[2];
	s32 z = (gx_divs(nz, (s32)p->area, 1 << 30) + 8) >> 4;
	return z < 0 ? 0 : z > 0xFFFFFF ? 0xFFFFFF
	                                : (u32)z;
}

static s32 wnorm(const s64 b[3], s32 bn[3])
{
	u64 m = 0;
	for (u32 k = 0; k < 3; k++)
	{
		u64 a = (u64)(b[k] < 0 ? -b[k] : b[k]);
		m = a > m ? a : m;
	}
	u32 bits = gx_bits64(m);
	u32 s = bits > 29 ? bits - 29 : 0;
	for (u32 k = 0; k < 3; k++)
		bn[k] = (s32)(b[k] >> s);
	return bn[0] + bn[1] + bn[2];
}

s32 gx_px_weights(const gx_prim* p, const s32 e[3], s32 bn[3])
{
	s64 b[3];
	bool lin = (p->flags & GX_PF_LINEAR) != 0;
	for (u32 k = 0; k < 3; k++)
		b[k] = lin ? (s64)e[k] : (s64)e[k] * p->n[k];
	s32 d = wnorm(b, bn);
	if (d <= 0 && !lin)
	{
		for (u32 k = 0; k < 3; k++)
			b[k] = e[k];
		d = wnorm(b, bn);
	}
	if (d <= 0)
	{
		bn[0] = 1;
		bn[1] = bn[2] = 0;
		d = 1;
	}
	return d;
}

s32 gx_px_color(const s32 c[3], const s32 bn[3], s32 d)
{
	s64 n = (s64)bn[0] * c[0] + (s64)bn[1] * c[1] + (s64)bn[2] * c[2];
	s32 r = (gx_divs(n, d, 1 << 30) + 128) >> 8;
	return r < 0 ? 0 : r > 255 ? 255
	                           : r;
}

#define TC_NLIM ((s64)1 << 47)

void gx_px_tc(const s32 t[3][3], const s32 bn[3], u32 dsh, s32 out[2])
{
	s64 nq = (s64)bn[0] * t[2][0] + (s64)bn[1] * t[2][1] + (s64)bn[2] * t[2][2];
	if (nq == 0)
	{
		out[0] = out[1] = 0;
		return;
	}
	for (u32 i = 0; i < 2; i++)
	{
		s64 ns = (s64)bn[0] * t[i][0] + (s64)bn[1] * t[i][1] + (s64)bn[2] * t[i][2];
		s64 q = nq;
		if (q < 0)
		{
			q = -q;
			ns = -ns;
		}
		u32 bits = gx_bits64((u64)q);
		u32 sh = bits > 31 ? bits - 31 : 0;
		s32 d = (s32)(q >> sh);
		s64 n, lim = (s64)d << 17;
		//n = ns 2^dsh / 2^sh , |ns| >= 2^47 saturates either way (lim < 2^48)
		if (sh >= dsh)
			n = ns >> (sh - dsh);
		else
		{
			n = ns < -TC_NLIM ? -TC_NLIM : ns > TC_NLIM ? TC_NLIM
			                                            : ns;
			n = (s64)((u64)n << (dsh - sh));
		}
		s32 r;
		if (n >= lim)
			r = (1 << 24) - 1;
		else if (n < -lim)
			r = -(1 << 24);
		else
		{
			r = (gx_divs(n * 8192, d, 1 << 30) + 1) >> 6;
			r = r<-(1 << 24) ? -(1 << 24) : r>(1 << 24) - 1 ? (1 << 24) - 1
			                                                : r;
		}
		out[i] = r;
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
