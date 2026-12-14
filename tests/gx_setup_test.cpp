//gx setup/ : the shared triangle setup , tile binning and the per pixel integer model (setup/setup.h)
//  binning : every tile's list is exactly the prims whose bbox touches it , in prim order
//  exactness : flat attributes come out exact (any w) , equal w gradients are the exact rational value
//    (n + 0.5 rounds up) , a 1:1 texel mapping gives the texel centers , q scales cancel
//  accuracy : random perspective triangles vs an f64 evaluation of the same formulas (z , colors within 1 ,
//    texcoords within 2/128 texel unless saturated)
//  projective : s/q far from 0 w/ non dyadic q (q keeps its own exponent) vs a long double model within 2/128
//  limits : 64 bit / guard band extremes don't overflow (edges , z , weights)
//  fog : the factor at the exact points (powers of 2) and vs an f64 model within 1/256
#include "unit.h"
#include "gx_util.h"
#include "gc/gx/setup/setup.h"
#include <math.h>

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

static u32 rs = 0x9E3779B9;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}
static f64 frnd(f64 lo, f64 hi)
{
	return lo + (hi - lo) * (f64)(rnd() & 0xFFFFFF) / 16777216.0;
}

static gx_snap S;
static gx_rs R;
static void st(u32 ntex, u32 ncol, u32 scale)
{
	memset(&S, 0, sizeof(S));
	S.bp[BP_SCISSOR_TL] = 342 | 342 << 12;
	S.bp[BP_SCISSOR_BR] = (342 + 527) | (342 + 639) << 12;
	S.bp[BP_SCISSOR_OFS] = 171 | 171 << 10;
	S.bp[BP_GENMODE] = ntex | ncol << 4;
	for (u32 i = 0; i < 16; i++)
		S.bp[BP_TC_SCALE + i] = scale - 1;
	gx_rs_setup(&R, &S);
}

//efb pixel coords (+ the 342 bias) , 12.4 rounded
static gx_svtx V(f64 x, f64 y, f32 z, f32 w, f32 c)
{
	gx_svtx v;
	memset(&v, 0, sizeof(v));
	v.x = (s32)floor((x + 342) * 16 + 0.5);
	v.y = (s32)floor((y + 342) * 16 + 0.5);
	v.z = z;
	v.w = w;
	for (u32 j = 0; j < 4; j++)
		v.clr[0][j] = v.clr[1][j] = c;
	for (u32 t = 0; t < 8; t++)
		v.tex[t][2] = 1;
	return v;
}

struct px_out
{
	bool in;
	u32 z;
	s32 c, tc[2];
};
static px_out eval(const gx_prim* p, s32 x, s32 y, u32 t = 0)
{
	px_out o;
	s32 e[3], bn[3];
	gx_px_edges(p, x, y, e);
	o.in = gx_px_in(p, e);
	o.z = gx_px_z(p, e);
	s32 d = gx_px_weights(p, e, bn);
	o.c = gx_px_color(p->c[0][0], bn, d);
	o.tc[0] = o.tc[1] = 0;
	if ((p->flags & GX_PF_NTEX) > t && !(p->flags & (GX_PF_TC0 << t)))
		gx_px_tc(p->t[t], bn, p->tsh >> (t * 4) & 15, o.tc);
	return o;
}

static void t_bins()
{
	st(0, 1, 1);
	static gx_prim p[300];
	u32 n = 0;
	for (u32 i = 0; i < 600 && n < 300; i++)
	{
		gx_tri t;
		f64 cx = frnd(-50, 700), cy = frnd(-50, 600), r = (rnd() & 3) ? 20 : 300;
		for (u32 k = 0; k < 3; k++)
			t.v[k] = V(cx + frnd(-r, r), cy + frnd(-r, r), 0, 1, 0);
		n += gx_prim_setup(&R, &t, &p[n]);
	}
	gx_bins b;
	gx_bins_init(&b);
	CHECK(gx_bin(&b, p, n));
	u32 tot = 0;
	for (u32 tl = 0; tl < GX_TILES; tl++)
	{
		s32 tx0 = (s32)(tl % GX_TILES_X) * GX_TILE, ty0 = (s32)(tl / GX_TILES_X) * GX_TILE;
		u32 k = 0;
		for (u32 i = 0; i < n; i++)
		{
			if (p[i].x1 < tx0 || p[i].x0 > tx0 + GX_TILE - 1 || p[i].y1 < ty0 || p[i].y0 > ty0 + GX_TILE - 1)
				continue;
			if (k >= b.count[tl] || b.idx[b.start[tl] + k] != i)
			{
				fails++;
				printf("FAIL gx_setup bins : tile %u entry %u\n", tl, k);
				break;
			}
			k++;
		}
		CHECK_EQ(k, b.count[tl]);
		tot += b.count[tl];
		if (b.count[tl])
			CHECK(tl >= b.lo && tl <= b.hi);
	}
	CHECK_EQ(tot, b.n);
	gx_bins_free(&b);
}

static void t_exact()
{
	//flat : any w , every covered pixel
	st(1, 1, 64);
	for (u32 r = 0; r < 50; r++)
	{
		gx_tri t;
		f32 z = (f32)(rnd() & 0xFFFFFF), c = (f32)(rnd() & 255);
		f64 s = (f64)(s32)(rnd() % 1024 - 512) / 128;
		for (u32 k = 0; k < 3; k++)
		{
			t.v[k] = V(frnd(0, 640), frnd(0, 528), z, (f32)frnd(0.01, 100), c);
			t.v[k].tex[0][0] = (f32)s;
			t.v[k].tex[0][1] = (f32)-s;
		}
		gx_prim p;
		if (!gx_prim_setup(&R, &t, &p))
			continue;
		u32 bad = 0;
		for (s32 y = p.y0; y <= p.y1; y++)
			for (s32 x = p.x0; x <= p.x1; x++)
			{
				px_out o = eval(&p, x, y);
				if (o.in && (o.z != (u32)z || o.c != (s32)c || o.tc[0] != (s32)(s * 64 * 128) || o.tc[1] != (s32)(-s * 64 * 128)))
					bad++;
			}
		CHECK_EQ(bad, 0);
	}
	//equal w gradient : red 0 at x 0 , 64 at x 64 : pixel x center has x + 0.5 , rounds up to x + 1
	st(1, 1, 64);
	gx_tri t;
	t.v[0] = V(0, 0, 0, 2, 0);
	t.v[1] = V(64, 0, 64, 2, 64);
	t.v[2] = V(0, 64, 0, 2, 0);
	//s 0 -> 1 over 64 pixels w/ 64 texels : texel centers , q 2 everywhere (s 0 -> 2)
	t.v[0].tex[0][2] = t.v[1].tex[0][2] = t.v[2].tex[0][2] = 2;
	t.v[1].tex[0][0] = 2;
	gx_prim p;
	CHECK(gx_prim_setup(&R, &t, &p));
	for (s32 x = 0; x < 63; x++)
	{
		px_out o = eval(&p, x, 0);
		CHECK_EQ(o.c, (u32)(x + 1));
		CHECK_EQ(o.tc[0], (u32)(x * 128 + 64));
		CHECK_EQ(o.tc[1], 0);
		//z 0 -> 64 alike : x + 0.5 -> x + 1
		CHECK_EQ(o.z, (u32)(x + 1));
	}
}

//f64 model of the same weights (exact rationals , then the same rounding)
static void t_accuracy()
{
	st(2, 1, 256);
	u32 n = 0, bad = 0;
	for (u32 r = 0; r < 400; r++)
	{
		gx_tri t;
		for (u32 k = 0; k < 3; k++)
		{
			t.v[k] = V(frnd(-20, 660), frnd(-20, 550), (f32)frnd(0, 16777215), (f32)frnd(0.5, 20), (f32)frnd(0, 255));
			t.v[k].tex[0][0] = (f32)frnd(-4, 4);
			t.v[k].tex[0][1] = (f32)frnd(-4, 4);
			t.v[k].tex[1][0] = (f32)frnd(-1, 1);
			t.v[k].tex[1][2] = (f32)frnd(0.5, 2);
		}
		gx_prim p;
		if (!gx_prim_setup(&R, &t, &p))
			continue;
		//vertex order after setup : match by z
		const gx_svtx* v[3] = { &t.v[0], &t.v[1], &t.v[2] };
		for (u32 k = 0; k < 3; k++)
			for (u32 j = 0; j < 3; j++)
				if (p.z[k] == (s32)floor(t.v[j].z * 16 + 0.5))
					v[k] = &t.v[j];
		for (u32 i = 0; i < 20; i++)
		{
			s32 x = p.x0 + (s32)(rnd() % (u32)(p.x1 - p.x0 + 1)), y = p.y0 + (s32)(rnd() % (u32)(p.y1 - p.y0 + 1));
			s32 e[3];
			gx_px_edges(&p, x, y, e);
			if (!gx_px_in(&p, e))
				continue;
			n++;
			f64 l[3], b[3], sb = 0;
			for (u32 k = 0; k < 3; k++)
			{
				l[k] = (f64)e[k] / p.area;
				b[k] = l[k] / v[k]->w;
				sb += b[k];
			}
			f64 z = 0, c = 0, ts[2] = { 0, 0 }, tq[2] = { 0, 0 };
			for (u32 k = 0; k < 3; k++)
			{
				z += l[k] * v[k]->z;
				c += b[k] / sb * v[k]->clr[0][0];
				for (u32 j = 0; j < 2; j++)
				{
					ts[j] += b[k] * v[k]->tex[j][0];
					tq[j] += b[k] * v[k]->tex[j][2];
				}
			}
			px_out o0 = eval(&p, x, y, 0), o1 = eval(&p, x, y, 1);
			f64 s0 = ts[0] / tq[0] * 256 * 128, s1 = ts[1] / tq[1] * 256 * 128;
			if (fabs((f64)o0.z - z) > 1 || fabs((f64)o0.c - c) > 1 || fabs((f64)o0.tc[0] - s0) > 2 || fabs((f64)o1.tc[0] - s1) > 2)
			{
				if (bad++ < 3)
					printf("FAIL gx_setup accuracy : z %u/%f c %d/%f s %d/%f %d/%f\n", o0.z, z, o0.c, c, o0.tc[0], s0, o1.tc[0], s1);
			}
		}
	}
	CHECK(n > 1000);
	CHECK_EQ(bad, 0);
}

static void t_projective()
{
	st(1, 0, 1024);
	u32 n = 0, bad = 0;
	for (u32 r = 0; r < 600; r++)
	{
		gx_tri t;
		f64 s[3], q[3];
		u32 mode = r % 3;
		for (u32 k = 0; k < 3; k++)
		{
			t.v[k] = V(frnd(0, 640), frnd(0, 528), (f32)k, 1, 0);
			q[k] = mode == 0 ? frnd(0.5, 2) : mode == 1 ? 0.1
			                                            : frnd(1e-3, 3e-3);
			s[k] = (mode == 0 ? frnd(50, 60) : mode == 1 ? frnd(0, 120)
			                                             : frnd(-120, 120)) *
			       q[k];
			t.v[k].tex[0][0] = (f32)s[k];
			t.v[k].tex[0][1] = (f32)(-s[k]);
			t.v[k].tex[0][2] = (f32)q[k];
			s[k] = t.v[k].tex[0][0];
			q[k] = t.v[k].tex[0][2];
		}
		gx_prim p;
		if (!gx_prim_setup(&R, &t, &p))
			continue;
		u32 m[3];
		for (u32 k = 0; k < 3; k++)
			m[k] = (u32)p.z[k] / 16;
		for (u32 i = 0; i < 40; i++)
		{
			s32 x = p.x0 + (s32)(rnd() % (u32)(p.x1 - p.x0 + 1)), y = p.y0 + (s32)(rnd() % (u32)(p.y1 - p.y0 + 1));
			s32 e[3];
			gx_px_edges(&p, x, y, e);
			if (!gx_px_in(&p, e))
				continue;
			long double bs = 0, bq = 0;
			for (u32 k = 0; k < 3; k++)
			{
				bs += (long double)e[k] * s[m[k]];
				bq += (long double)e[k] * q[m[k]];
			}
			long double want = bs / bq * 1024 * 128;
			px_out o = eval(&p, x, y, 0);
			if (fabsl(want) >= 16777215)
				continue;
			n++;
			if (fabsl((long double)o.tc[0] - want) > 2 || fabsl((long double)o.tc[1] + want) > 3)
			{
				if (bad++ < 3)
					printf("FAIL gx_setup projective : mode %u px %d,%d s %d t %d want %.2Lf\n", mode, x, y, o.tc[0], o.tc[1], want);
			}
		}
	}
	CHECK(n > 5000);
	CHECK_EQ(bad, 0);
}

static void t_limits()
{
	//guard band corner to corner , w ratio 1e6 , z out of range , texcoords huge and tiny
	st(1, 1, 65536);
	gx_tri t;
	t.v[0] = V(-342, -342, -5e8f, 1e-3f, 0);
	t.v[1] = V(2047 - 342, -342, 5e8f, 1e3f, 255);
	t.v[2] = V(-342, 2047 - 342, 16777215, 1, 128);
	t.v[0].tex[0][0] = 1e30f;
	t.v[1].tex[0][0] = -1e-30f;
	t.v[2].tex[0][2] = 0;
	gx_prim p;
	CHECK(gx_prim_setup(&R, &t, &p));
	u32 bad = 0;
	for (s32 y = -1; y <= 528; y += 7)
		for (s32 x = -1; x <= 640; x += 7)
		{
			px_out o = eval(&p, x, y);
			bad += o.z > 0xFFFFFF || o.c < 0 || o.c > 255 || o.tc[0] < -(1 << 24) || o.tc[0] >= (1 << 24);
		}
	CHECK_EQ(bad, 0);
	//edges at the guard band extremes stay exact (wrapping 32 bit evaluation == 64 bit)
	for (u32 r = 0; r < 2000; r++)
	{
		for (u32 k = 0; k < 3; k++)
			t.v[k] = V(frnd(-342, 2047 - 342), frnd(-342, 2047 - 342), 0, 1, 0);
		if (!gx_prim_setup(&R, &t, &p))
			continue;
		s32 x = p.x0 - 1 + (s32)(rnd() % (u32)(p.x1 - p.x0 + 3)), y = p.y0 - 1 + (s32)(rnd() % (u32)(p.y1 - p.y0 + 3));
		s32 e[3];
		gx_px_edges(&p, x, y, e);
		s64 sum = (s64)e[0] + e[1] + e[2];
		CHECK_EQ(sum, (s64)p.area);
	}
}

static u32 fogreg(f32 f)
{
	u32 b;
	memcpy(&b, &f, 4);
	return (b >> 12 & 0x7FFFF) | (b >> 31) << 19;
}

static void t_fog()
{
	gx_snap s;
	memset(&s, 0, sizeof(s));
	gx_fog f;
	//ortho , a 1 , c 0 : f = z / 2^24
	const u32 want[8] = { 0, 0, 128, 0, 240, 192, 16, 64 };
	for (u32 ty = 2; ty < 8; ty++)
	{
		if (ty == 3)
			continue;
		s.bp[BP_FOG0] = fogreg(1.0f);
		s.bp[BP_FOG0 + 3] = 1 << 20 | ty << 21;
		gx_fog_setup(&f, &s);
		CHECK_EQ(gx_fog_factor(&f, 0, 0, 0x800000), want[ty]);
	}
	//perspective vs f64 , random parameters
	u32 bad = 0;
	for (u32 r = 0; r < 20000; r++)
	{
		f32 a = (f32)frnd(0.01, 2), c = (f32)frnd(-1, 1);
		u32 bm = 0x400000 + (rnd() & 0x3FFFFF), bs = rnd() % 4, z = rnd() & 0xFFFFFF, ty = 2 + rnd() % 6;
		ty = ty == 3 ? 2 : ty;
		s.bp[BP_FOG0] = fogreg(a);
		s.bp[BP_FOG0 + 1] = bm;
		s.bp[BP_FOG0 + 2] = bs;
		s.bp[BP_FOG0 + 3] = fogreg(c) | ty << 21;
		gx_fog_setup(&f, &s);
		s32 den = (s32)bm - (s32)(z >> bs);
		f64 af, cf;
		u32 ab = s.bp[BP_FOG0] << 12, cb = (s.bp[BP_FOG0 + 3] & 0x7FFFF) << 12;
		f32 t32;
		memcpy(&t32, &ab, 4);
		af = t32;
		memcpy(&t32, &cb, 4);
		cf = c < 0 ? -(f64)t32 : (f64)t32;
		f64 ze = den > 0 ? af * 16777216.0 / den : 1e30;
		f64 fv = ze - cf;
		fv = fv < 0 ? 0 : fv > 1 ? 1
		                         : fv;
		f64 g = ty == 2 ? fv : ty == 4     ? 1 - pow(2, -8 * fv)
		                       : ty == 5   ? 1 - pow(2, -8 * fv * fv)
		                         : ty == 6 ? pow(2, -8 * (1 - fv))
		                                   : pow(2, -8 * (1 - fv) * (1 - fv));
		f64 e = fabs((f64)gx_fog_factor(&f, 0, 0, z) - g * 256);
		if (e > 1)
		{
			if (bad++ < 3)
				printf("FAIL gx_setup fog : type %u a %g c %g z %06X : %u vs %f\n", ty, af, cf, z, gx_fog_factor(&f, 0, 0, z), g * 256);
		}
	}
	CHECK_EQ(bad, 0);
}

static int gx_setup_tests()
{
	fails = 0;
	t_bins();
	t_exact();
	t_accuracy();
	t_projective();
	t_limits();
	t_fog();
	return fails;
}
UNIT_TEST(gx_setup, gx_setup_tests);
