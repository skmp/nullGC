//triangle setup unit : gx_prim_setup (setup.h has the formulas) in port sized products , what it takes to move the setup
//from the arm into the fpga . not part of the v0.1 command stream (the arm sends prim records , COMMANDS.md 5.4) , the
//fuzz (gx_model --fuzz) holds it to gx_prim_setup's bits , gx_model --mults prints its products
//
//number formats : floats are taken apart once , 24 bit mantissas from there . products by n (a BP_TC_SCALE size , 17 bits
//unsigned) are 24x17 , the spec's wrap to 18 integer bits just drops the product's top
#include "mdl.h"
#include "gc/gx/setup/rcp.h"
#include "gc/gx/xf/xf_fp.h"

static INLINE u32 bits64(u64 v)
{
	return v ? 64 - (u32)__builtin_clzll(v) : 0;
}

static INLINE s64 shr(s64 v, s32 n)
{
	return n >= 0 ? v >> n : (s64)((u64)v << -n);
}

//m 2^e , m 24 bits (0 : 0 , nan)
struct su_f
{
	bool s;
	u32 m;
	s32 e;
};
static su_f fdec(f32 v)
{
	u32 b;
	memcpy(&b, &v, 4);
	u32 x = b >> 23 & 0xFF;
	if (!x || (x == 255 && b << 9))
		return { false, 0, (s32)x - 150 };
	return { (b >> 31) != 0, (b & 0x7FFFFF) | 0x800000, (s32)x - 150 };
}

//1/a , a 25 bits : the table (9x8) , a newton step in two products (25x16 , 27x16) . sh 14 : the xf's , 13 : the setup's
static u32 rcp(u32 u, u32 a, u32 sh)
{
	u32 f = (a >> 10) - 16384;
	u32 g = (gx_rcp_tab[f >> 8][0] * 256u - (u32)mul(u, gx_rcp_tab[f >> 8][1], -9, f & 255, -8)) >> 8;
	u64 c = (((u64)1 << 40) - 1 - (u64)mul(u, a, -25, g, -16)) >> sh;
	return (u32)((u64)mul(u, (s64)c, -27, g, -16) >> 16);
}

//the xf's 1/w and product on floats (xf_fp.h)
static f32 fput(bool s, s32 e, u32 m)
{
	u32 b = (u32)s << 31 | (u32)e << 23 | (m & 0x7FFFFF);
	f32 v;
	memcpy(&v, &b, 4);
	return v;
}
static f32 fnan()
{
	return fput(false, 255, 0x400000);
}
static f32 f_rcp(u32 u, f32 w)
{
	u32 b;
	memcpy(&b, &w, 4);
	bool s = b >> 31;
	u32 e = b >> 23 & 0xFF, m = b & 0x7FFFFF;
	if (e == 255 && m)
		return fnan();
	if (!e)
		return fput(s, 255, 0);
	if (e > 252)
		return fput(s, 0, 0);
	return fput(s, 253 - (s32)e, rcp(u, (m | 0x800000) << 1, 14));
}
static f32 f_mul(u32 u, f32 a, f32 b)
{
	u32 x, y;
	memcpy(&x, &a, 4);
	memcpy(&y, &b, 4);
	//nan , inf , 0 , denormals : the reference's (not a datapath)
	if ((x >> 23 & 0xFF) % 255 == 0 || (y >> 23 & 0xFF) % 255 == 0)
		return xf_mul(a, b);
	su_f f = fdec(a), g = fdec(b);
	u64 p = (u64)mul(u, f.m, -24, g.m, -24);
	u32 h = (u32)(p >> 47);
	s32 e = f.e + g.e + 23 + 150 + (s32)h;
	if (e <= 0 || e >= 255)
		return fput(f.s != g.s, e <= 0 ? 0 : 255, 0);
	return fput(f.s != g.s, e, (u32)(p >> (23 + h)));
}

struct su_t
{
	s32 x0, y0, ex;
	s64 w[4];//26 bits signed
	s32 qx, qy;
};

//slopes : d 27 bits , four products . n fraction bits under 2^-15 : 16 for the colors
static void slopes(const su_t* t, u32 u, const s32 q[3], s32 wd, s32 n, s64* sx, s64* sy)
{
	s64 d1 = (s64)q[1] - q[0], d2 = (s64)q[2] - q[0];
	*sx = shr(mul(u, d1, wd, t->w[0], 26) + mul(u, d2, wd, t->w[1], 26), t->ex - 5 - n);
	*sy = shr(mul(u, d1, wd, t->w[2], 26) + mul(u, d2, wd, t->w[3], 26), t->ex - 5 - n);
}
//a constant : the plane from v0 to the first quad's anchor (cx , cy : 16 bits) , less the bits the floor to 2^-1 at v0 drops
//(the low 14 of Sx x0 + Sy y0 + r)
static u64 konst(const su_t* t, u32 u, s32 q0, u64 sx, u64 sy, u64 r, bool tc, u32 w)
{
	s32 cx = (tc ? 12 * (t->qx & ~1) + 6 : 12 * (t->qx | 1)) - t->x0, cy = (tc ? 12 * (t->qy & ~1) + 6 : 12 * (t->qy | 1)) - t->y0;
	u32 lo = (u32)mul(u, sx & 0x3FFF, -14, t->x0 & 0x3FFF, -14) + (u32)mul(u, sy & 0x3FFF, -14, t->y0 & 0x3FFF, -14) + (u32)r;
	u64 c = w == 32 ? (u64)mul(u, sx & 0xFFFF, -16, cx, 16) + ((u64)mul(u, (s16)(sx >> 16), 16, cx, 16) << 16) + (u64)mul(u, sy & 0xFFFF, -16, cy, 16) + ((u64)mul(u, (s16)(sy >> 16), 16, cy, 16) << 16)
	                : mulw(u, sx, w, cx, 16) + mulw(u, sy, w, cy, 16);
	return ((u64)(s64)q0 << 15) + c - r - ((0 - lo) & 0x3FFF);
}

static void put64(u32 o[2], u64 v)
{
	o[0] = (u32)v;
	o[1] = (u32)(v >> 32);
}
static void plane(const su_t* t, u32 u, const s32 q[3], bool tc, gx_pl* o)
{
	s64 sx, sy;
	u32 w = tc ? 64 : MDL_ZW;
	slopes(t, u, q, tc ? 27 : 25, 0, &sx, &sy);
	//z : 48 bits are kept , sign extended in the record
	put64(o->k, (u64)mdl_sx(konst(t, u, q[0], (u64)sx, (u64)sy, 0, tc, w), w));
	put64(o->sx, (u64)mdl_sx((u64)sx, w));
	put64(o->sy, (u64)mdl_sx((u64)sy, w));
}
static void plane_c(const su_t* t, const s32 q[3], gx_plc* o)
{
	s64 fx, fy;
	slopes(t, MU_SU_C, q, 9, 16, &fx, &fy);
	s64 r = (mul(MU_SU_C, fx & 0xFFFF, -16, t->x0, 16) + mul(MU_SU_C, fy & 0xFFFF, -16, t->y0, 16) + 0xFFFF) >> 16;
	o->sx = (s32)(fx >> 16);
	o->sy = (s32)(fy >> 16);
	o->k = (s32)konst(t, MU_SU_C, q[0], (u64)(s64)o->sx, (u64)(s64)o->sy, (u64)r, false, 32);
}

static INLINE u64 shlw(u64 v, s32 n)
{
	return n < 64 ? v << n : 0;
}

//|s| to 20 fraction bits , *x : the shift left its 24 bits still need
static INLINE u32 tc_fix(const su_f* s, s32* x)
{
	s32 sh = s->e + 20;
	*x = sh > 0 ? sh : 0;
	return sh > 0 ? s->m : sh > -24 ? s->m >> -sh
	                                : 0;
}
//floor(log2) of v 2^e texels , 18 integer bits of them , two's complement
static s32 tc_log(u64 v, s32 e)
{
	u32 b = bits64(v);
	if ((s32)b + e > 17)
	{
		u64 m = e >= 18 ? 0 : ~(u64)0 >> (46 + e);
		v &= m;
		v = v > m >> 1 ? m + 1 - v : v;
		b = bits64(v);
		b = v && (s32)b + e > 17 ? (u32)(17 - e) : b;
	}
	return b ? (s32)b - 1 + e : -1000;
}
static INLINE s32 tc_k(s32 m)
{
	return m <= 9 ? 14 : 23 - m;
}

//v : 18 integer bits of it count , f fraction bits -> the plane integer : floor at hi bits , - 1 over 0 (or at it : z) , cut
//to k bits , 26 bits signed
static s32 tc_int(u64 v, s32 f, s32 hi, s32 k, bool z)
{
	s64 p = mdl_sx(v, (u32)(18 + f)), o = ((p >> (f - hi)) - (p > 0 || (z && !p))) >> (hi - k);
	const s64 l = 1 << 25;
	return (s32)(o < -l ? -l : o > l - 1 ? l - 1
	                                     : o);
}

static u32 tc_aff(const f32 v[3], u32 n, s32 o[3])
{
	const u32 u = MU_SU_TA;
	su_f s[3];
	s32 m = -1000;
	for (u32 i = 0; i < 3; i++)
	{
		s[i] = fdec(v[i]);
		s32 b = tc_log((u64)mul(u, s[i].m, -24, n, -17), s[i].e);
		m = b > m ? b : m;
	}
	s32 k = tc_k(m), hi = k + 2 < 15 ? k + 2 : 15;
	for (u32 i = 0; i < 3; i++)
	{
		s32 x;
		u32 t = tc_fix(&s[i], &x);
		u64 p = (u64)mul(u, t, -24, n, -17);
		o[i] = tc_int(shlw(s[i].s && t ? 0 - (p + n) : p, x), 20, hi, k, false);
	}
	return (u32)(k + (m == 16));
}

static u32 tc_prj(const f32 v[3], s32 e, const su_f iw[3], u32 n, s32 o[3])
{
	const u32 u = MU_SU_TP;
	su_f s[3];
	s32 m = -1000;
	for (u32 i = 0; i < 3; i++)
	{
		s[i] = fdec(v[i]);
		s[i].e -= e;
		s32 b = tc_log(mulw(u, (u64)mul(u, s[i].m, -24, iw[i].m, -24) >> 1, 47, n, -17), s[i].e + iw[i].e + 1);
		m = b > m ? b : m;
	}
	s32 k = tc_k(m), hi = k + 6 < 19 ? k + 6 : 19;
	for (u32 i = 0; i < 3; i++)
	{
		s32 x;
		//2^24 at most
		u64 t = tc_fix(&s[i], &x) + s[i].s;
		t = (u64)mul(u, (s64)t, -25, iw[i].m, -24);
		x += iw[i].e + 8;
		u32 b = bits64(t);
		if (b > 24)
		{
			t >>= b - 24;
			x += (s32)b - 24;
		}
		//t 2^x , 2^-28
		if (x < 0)
		{
			t = x > -24 ? t >> -x : 0;
			x = 0;
		}
		u64 p = shlw((u64)mul(u, (s64)t, -24, n, -17), x);
		//t << x is 0 : no ones' complement
		o[i] = tc_int(s[i].s && shlw(t, x) ? 0 - (p + n) : p, 28, hi, k, true);
	}
	return (u32)(k + (m == 16));
}

static INLINE s32 fmaxe(su_f v, s32 m)
{
	s32 b = v.e + (v.m > 0x800000 ? 24 : 23);
	return v.m && b > m ? b : m;
}

//texcoord i : iw : 1/w of the vertices (the xf has them already , the window transform's)
static void su_tc(const gx_rs* rs, const gx_tri* t, const su_t* su, const f32 iw[3], u32 i, gx_prim* p)
{
	const gx_svtx* v = t->v;
	f32 st[2][3], q[3];
	bool z = true;
	for (u32 k = 0; k < 3; k++)
	{
		st[0][k] = v[k].tex[i][0];
		st[1][k] = v[k].tex[i][1];
		q[k] = v[k].tex[i][2];
		z = z && !(fdec(st[0][k]).m | fdec(st[1][k]).m);
	}
	bool aff = q[0] == q[1] && q[0] == q[2] && v[0].w == v[1].w && v[0].w == v[2].w;
	u32 u = aff ? MU_SU_TA : MU_SU_TP;
	su_f f[3];
	s32 o[3], eq = -1000;
	if (!aff)
	{
		su_f g[3];
		s32 m = -1000;
		for (u32 k = 0; k < 3; k++)
			eq = fmaxe(fdec(q[k]), eq);
		for (u32 k = 0; k < 3; k++)
		{
			f[k] = fdec(iw[k]);
			g[k] = q[k] == 1.0f ? f[k] : fdec(f_mul(u, iw[k], q[k]));
			g[k].e -= eq;
			m = fmaxe(g[k], m);
		}
		z = m == -1000;
		for (u32 k = 0; k < 3; k++)
		{
			f[k].e -= m;
			g[k].e -= m;
			//24 fraction bits , 1 at most
			s32 sh = g[k].e + 24;
			s32 a = !g[k].m ? 0 : sh >= 0    ? (s32)(g[k].m << sh)
			                      : sh < -31 ? 0
			                                 : (s32)(g[k].m >> -sh);
			o[k] = g[k].s ? -a : a;
		}
	}
	else
	{
		u32 e = fdec(q[0]).e + 150;
		z = z || e == 0 || e == 255 || q[0] != q[0];
	}
	if (z)
	{
		p->flags |= GX_PF_TC0 << i;
		return;
	}
	if (aff)
		p->flags |= GX_PF_TCA << i;
	else
		plane(su, u, o, true, &p->t[i][2]);
	f32 r = aff && q[0] != 1.0f ? f_rcp(u, q[0]) : 1.0f;
	for (u32 j = 0; j < 2; j++)
	{
		u32 n = rs->tcs[i][j];
		if (aff && q[0] != 1.0f)
			for (u32 k = 0; k < 3; k++)
				st[j][k] = f_mul(u, st[j][k], r);
		u32 k = aff ? tc_aff(st[j], n, o) : tc_prj(st[j], eq, f, n, o);
		p->tk[j] |= k << (i * 4);
		plane(su, u, o, true, &p->t[i][j]);
	}
}

static INLINE s32 qint(f32 v, s32 m)
{
	return v >= (f32)m ? m : v > 0 ? (s32)v
	                               : 0;
}

//v / 12 : a third (a constant) and 2 bits
static INLINE s32 fdiv12(s32 v)
{
	return (s32)((u32)(v + 12 * 1024) / 12) - 1024;
}

bool mdl_su_prim(const gx_rs* rs, const gx_tri* t, gx_prim* p)
{
	const gx_svtx* v = t->v;
	const u32 u = MU_SU;
	memset(p, 0, sizeof(*p));
	s32 x[3] = { v[0].x, v[1].x, v[2].x }, y[3] = { v[0].y, v[1].y, v[2].y };
	//30 bits signed
	s32 area = (s32)(mul(u, x[1] - x[0], 16, y[2] - y[0], 16) - mul(u, x[2] - x[0], 16, y[1] - y[0], 16));
	if (!area)
		return false;
	s32 x0 = x[0], x1 = x[0], y0 = y[0], y1 = y[0];
	for (u32 k = 1; k < 3; k++)
	{
		x0 = x[k] < x0 ? x[k] : x0;
		x1 = x[k] > x1 ? x[k] : x1;
		y0 = y[k] < y0 ? y[k] : y0;
		y1 = y[k] > y1 ? y[k] : y1;
	}
	x0 = fdiv12(x0 + 5) - rs->ofs_x;
	x1 = fdiv12(x1 - 6) - rs->ofs_x;
	y0 = fdiv12(y0 + 5) - rs->ofs_y;
	y1 = fdiv12(y1 - 6) - rs->ofs_y;
	p->x0 = x0 > rs->sc_x0 ? x0 : rs->sc_x0;
	p->y0 = y0 > rs->sc_y0 ? y0 : rs->sc_y0;
	p->x1 = x1 < rs->sc_x1 ? x1 : rs->sc_x1;
	p->y1 = y1 < rs->sc_y1 ? y1 : rs->sc_y1;
	if (p->x0 > p->x1 || p->y0 > p->y1)
		return false;
	//1/area and the weights
	su_t su;
	u32 a = (u32)(area < 0 ? -area : area);
	su.x0 = x[0];
	su.y0 = y[0];
	su.ex = (s32)bits64(a) - 1;
	s64 m = rcp(u, su.ex > 24 ? a >> (su.ex - 24) : a << (24 - su.ex), 13);
	m = area < 0 ? -m : m;
	su.w[0] = mul(u, y[2] - y[0], 16, m, 26) >> 15;
	su.w[1] = mul(u, y[0] - y[1], 16, m, 26) >> 15;
	su.w[2] = mul(u, x[0] - x[2], 16, m, 26) >> 15;
	su.w[3] = mul(u, x[1] - x[0], 16, m, 26) >> 15;
	su.qx = (p->x0 & ~1) + rs->ofs_x;
	su.qy = (p->y0 & ~1) + rs->ofs_y;
	//edges : v1 , v2 swapped when the area is negative
	s32 rx = (p->x0 + rs->ofs_x) * GX_SU_ONE + GX_SU_HALF, ry = (p->y0 + rs->ofs_y) * GX_SU_ONE + GX_SU_HALF;
	for (u32 k = 0; k < 3; k++)
	{
		static const u8 next[2][3] = { { 1, 2, 0 }, { 2, 0, 1 } };
		//edge k goes from the vertex after k to the one before it
		u32 b = k && area < 0 ? 3 - k : k, i = next[area < 0][b], j = next[area > 0][b];
		s32 dx = x[j] - x[i], dy = y[j] - y[i];
		p->e[k] = (s32)(u32)(mul(u, dx, 16, ry - y[i], 16) - mul(u, dy, 16, rx - x[i], 16));
		p->dx[k] = -dy * GX_SU_ONE;
		p->dy[k] = dx * GX_SU_ONE;
		p->bias |= (u32) !(dy < 0 || (dy == 0 && dx > 0)) << k;
	}
	p->flags = rs->ntex | rs->ncol << GX_PF_NCOL_SH;
	s32 q[3];
	for (u32 k = 0; k < 3; k++)
		q[k] = qint(v[k].z, 0xFFFFFF);
	plane(&su, u, q, false, &p->z);
	for (u32 c = 0; c < rs->ncol; c++)
		for (u32 j = 0; j < 4; j++)
		{
			for (u32 k = 0; k < 3; k++)
				q[k] = qint(v[k].clr[c][j], 255);
			plane_c(&su, q, &p->c[c][j]);
		}
	if (!rs->ntex)
		return true;
	f32 iw[3];
	bool eq = v[0].w == v[1].w && v[0].w == v[2].w, need = !eq;
	for (u32 i = 0; i < rs->ntex; i++)
		need = need || v[0].tex[i][2] != v[1].tex[i][2] || v[0].tex[i][2] != v[2].tex[i][2];
	for (u32 k = 0; k < 3 && need; k++)
		iw[k] = f_rcp(MU_SU_TP, v[k].w);
	for (u32 i = 0; i < rs->ntex; i++)
		su_tc(rs, t, &su, iw, i, p);
	return true;
}
