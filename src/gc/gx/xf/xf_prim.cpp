//primitive assembly , clipping , culling , setup (module xf/)
//
//assembly : quads (and 0x88) split (0 1 2) (0 2 3) , strips flip every odd triangle to keep the winding ,
//fans (0 i-1 i) , line strips , leftover vertices are dropped
//clipping (homogeneous clip space , before the divide) : w >= XF_W_MIN , near (z >= -w) , far (z <= 0) , and a
//guard band : window x/y (the +342 bias included) in [XF_GB_MIN , XF_GB_MAX] = [0 , 2047] , the range of
//the 11 bit scissor regs , so everything a scissor can reach is drawn whole and nothing outside it reaches the
//rasterizer . the hw clips to a guard band too , its exact size isn't documented : this one is our choice .
//sutherland-hodgman , an edge is always interpolated from its inside end so shared edges clip the same way
//setup : window x/y = x/w * scale + offset , rounded to the nearest 1/16 (GX_SU_FRAC) , window z = z/w * scale +
//offset as a float . culling (BP_GENMODE bits 14-15 : 1 back , 2 front , 3 all triangles) on the su area :
//front facing = clockwise on screen (y down) as the gx api defines it . zero area triangles are dropped
//lines/points (BP_LINE_PT) : width/size in 1/6 pixel units , a line is widened across its minor axis (x major :
//in y) , a point is a square around the vertex . the field aspect bit (22) halves the vertical extent .
//texcoord offsets (1/16 .. 1 , in normalized coordinates , times q since s t q aren't divided yet) go to the
//far side across a line , to the right (s) / bottom (t) corners of a point , for coords w/ the enable bit in
//their BP_TC_SCALE reg (18 lines , 19 points) ; bits 16 (range bias) and 17 (cylindrical wrap) aren't
//implemented (sw_raster.cpp)
#include "xf.h"
#include "xf_int.h"
#include "gc/gx/gx_cp.h"
#include <math.h>

#define XF_CLIP_MAX 16//3 + one per plane

//clip planes , in the order they're applied
enum
{
	CP_W,
	CP_NEAR,
	CP_FAR,
	CP_LEFT,
	CP_RIGHT,
	CP_TOP,
	CP_BOTTOM,
	CP_N
};

//signed distance , inside >= 0 (a nan is outside)
static INLINE f32 pdist(const f32* a, u32 p)
{
	const f32* vp = xf_st.vp;
	switch (p)
	{
	case CP_W:
		return a[3] - XF_W_MIN;
	case CP_NEAR:
		return a[2] + a[3];
	case CP_FAR:
		return -a[2];
	case CP_LEFT:
		return a[0] * vp[0] + (vp[3] - XF_GB_MIN) * a[3];
	case CP_RIGHT:
		return (XF_GB_MAX - vp[3]) * a[3] - a[0] * vp[0];
	case CP_TOP:
		return a[1] * vp[1] + (vp[4] - XF_GB_MIN) * a[3];
	default:
		return (XF_GB_MAX - vp[4]) * a[3] - a[1] * vp[1];
	}
}

static u32 outcode(const xf_vert* v)
{
	u32 m = 0;
	for (u32 p = 0; p < CP_N; p++)
		if (!(pdist(v->a, p) >= 0))
			m |= 1 << p;
	return m;
}

static u32 nattr()
{
	return XV_T + xf_st.ntex * 3;
}

static void lerp(const xf_vert* a, const xf_vert* b, f32 t, xf_vert* o)
{
	u32 n = nattr();
	for (u32 k = 0; k < n; k++)
		o->a[k] = a->a[k] + t * (b->a[k] - a->a[k]);
	for (u32 k = n; k < XV_N; k++)
		o->a[k] = 0;
}

static s32 su(f32 v)
{
	if (!(v > -4096.0f))
		v = -4096.0f;
	if (v > 8192.0f)
		v = 8192.0f;
	return (s32)floorf(v * (f32)GX_SU_ONE + 0.5f);
}

void xf_setup_vtx(const xf_vert* v, gx_svtx* o)
{
	const f32* a = v->a;
	const f32* vp = xf_st.vp;
	f32 iw = 1.0f / a[3];
	o->x = su(a[0] * iw * vp[0] + vp[3]);
	o->y = su(a[1] * iw * vp[1] + vp[4]);
	o->z = a[2] * iw * vp[2] + vp[5];
	o->w = a[3];
	memcpy(o->clr, &a[XV_C], sizeof(o->clr));
	memcpy(o->tex, &a[XV_T], sizeof(o->tex));
}

static void tri_out(const gx_svtx* a, const gx_svtx* b, const gx_svtx* c, u32 flags)
{
	s64 area = (s64)(b->x - a->x) * (c->y - a->y) - (s64)(c->x - a->x) * (b->y - a->y);
	if (!area)
		return;
	if (!flags)
	{
		if (area < 0)
		{
			if (xf_st.cull == 1)
				return;
			flags = GX_TRI_BACK;
		}
		else if (xf_st.cull == 2)
			return;
	}
	gx_tri* t = gx_tri_new();
	t->v[0] = *a;
	t->v[1] = *b;
	t->v[2] = *c;
	t->flags = flags;
}

static void tri(const xf_vert* a, const xf_vert* b, const xf_vert* c)
{
	if (xf_st.cull == 3)
		return;
	u32 oa = outcode(a), ob = outcode(b), oc = outcode(c);
	gx_svtx s[XF_CLIP_MAX];
	if (oa & ob & oc)
		return;
	if (!(oa | ob | oc))
	{
		xf_setup_vtx(a, &s[0]);
		xf_setup_vtx(b, &s[1]);
		xf_setup_vtx(c, &s[2]);
		tri_out(&s[0], &s[1], &s[2], 0);
		return;
	}
	xf_vert pool[XF_CLIP_MAX];
	u32 pn = 0;
	const xf_vert* l0[XF_CLIP_MAX];
	const xf_vert* l1[XF_CLIP_MAX];
	const xf_vert** in = l0;
	const xf_vert** out = l1;
	in[0] = a;
	in[1] = b;
	in[2] = c;
	u32 n = 3;
	u32 planes = oa | ob | oc;
	for (u32 p = 0; p < CP_N && n >= 3; p++)
	{
		if (!(planes & (1 << p)))
			continue;
		f32 dd[XF_CLIP_MAX];
		for (u32 i = 0; i < n; i++)
			dd[i] = pdist(in[i]->a, p);
		u32 m = 0;
		for (u32 i = 0; i < n; i++)
		{
			u32 j = i + 1 == n ? 0 : i + 1;
			bool ii = dd[i] >= 0, ij = dd[j] >= 0;
			if (ii)
				out[m++] = in[i];
			if (ii != ij && m < XF_CLIP_MAX && pn < XF_CLIP_MAX)
			{
				xf_vert* nv = &pool[pn++];
				if (ii)
					lerp(in[i], in[j], dd[i] / (dd[i] - dd[j]), nv);
				else
					lerp(in[j], in[i], dd[j] / (dd[j] - dd[i]), nv);
				out[m++] = nv;
			}
		}
		const xf_vert** t = in;
		in = out;
		out = t;
		n = m;
	}
	if (n < 3)
		return;
	for (u32 i = 0; i < n; i++)
		xf_setup_vtx(in[i], &s[i]);
	for (u32 i = 1; i + 1 < n; i++)
		tri_out(&s[0], &s[i], &s[i + 1], 0);
}

//texcoord offset in 1/16 units : none , 1/16 , 1/8 , 1/4 , 1/2 , 1
static f32 tc_off(u32 sel)
{
	static const u8 o[8] = { 0, 1, 2, 4, 8, 16, 0, 0 };
	return (f32)o[sel & 7] / 16.0f;
}

//adds off * q to component k (0 s , 1 t) of the coords enabled in en
static void tex_ofs(gx_svtx* v, u32 en, u32 k, f32 off)
{
	if (off == 0)
		return;
	for (u32 i = 0; i < xf_st.ntex; i++)
		if (en & (1 << i))
			v->tex[i][k] += off * v->tex[i][2];
}

//half a width in 1/6 pixel units as su units , rounded
static s32 half_su(u32 w6, bool halve)
{
	u32 num = w6 * GX_SU_ONE;
	u32 den = halve ? 24 : 12;
	return (s32)((num * 2 + den) / (den * 2));
}

static void line(const xf_vert* a, const xf_vert* b)
{
	u32 oa = outcode(a), ob = outcode(b);
	if (oa & ob)
		return;
	xf_vert ca, cb;
	if (oa | ob)
	{
		f32 t0 = 0, t1 = 1;
		u32 planes = oa | ob;
		for (u32 p = 0; p < CP_N; p++)
		{
			if (!(planes & (1 << p)))
				continue;
			f32 da = pdist(a->a, p), db = pdist(b->a, p);
			if (!(da >= 0) && !(db >= 0))
				return;
			if (da != da || db != db)
				return;
			f32 t = da / (da - db);
			if (da < 0)
			{
				if (t > t0)
					t0 = t;
			}
			else if (db < 0)
			{
				if (t < t1)
					t1 = t;
			}
		}
		if (t0 > t1)
			return;
		lerp(a, b, t0, &ca);
		lerp(a, b, t1, &cb);
		if (t0 == 0)
			ca = *a;
		if (t1 == 1)
			cb = *b;
		a = &ca;
		b = &cb;
	}
	gx_svtx p[4];
	xf_setup_vtx(a, &p[0]);
	xf_setup_vtx(b, &p[3]);
	p[1] = p[0];
	p[2] = p[3];
	u32 lp = xf_st.line_pt;
	s32 dx = p[3].x - p[0].x, dy = p[3].y - p[0].y;
	bool xmaj = (dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy);
	u32 w6 = lp & 0xFF;
	s32 h = half_su(w6, xmaj && (lp >> 22 & 1));
	f32 off = tc_off(lp >> 16);
	//p0 p3 : the - side , p1 p2 : the + side
	for (u32 i = 0; i < 4; i++)
	{
		s32 sg = (i == 1 || i == 2) ? h : -h;
		if (xmaj)
			p[i].y += sg;
		else
			p[i].x += sg;
	}
	tex_ofs(&p[1], xf_st.tc_ofs & 0xFF, xmaj ? 1 : 0, off);
	tex_ofs(&p[2], xf_st.tc_ofs & 0xFF, xmaj ? 1 : 0, off);
	tri_out(&p[0], &p[1], &p[2], GX_TRI_LINE);
	tri_out(&p[0], &p[2], &p[3], GX_TRI_LINE);
}

static void point(const xf_vert* a)
{
	if (outcode(a))
		return;
	gx_svtx c[4];
	xf_setup_vtx(a, &c[0]);
	c[1] = c[2] = c[3] = c[0];
	u32 lp = xf_st.line_pt;
	u32 s6 = (lp >> 8) & 0xFF;
	s32 hx = half_su(s6, false), hy = half_su(s6, lp >> 22 & 1);
	f32 off = tc_off(lp >> 19);
	u32 en = xf_st.tc_ofs >> 8;
	//top left , top right , bottom right , bottom left
	c[0].x -= hx;
	c[0].y -= hy;
	c[1].x += hx;
	c[1].y -= hy;
	c[2].x += hx;
	c[2].y += hy;
	c[3].x -= hx;
	c[3].y += hy;
	tex_ofs(&c[1], en, 0, off);
	tex_ofs(&c[2], en, 0, off);
	tex_ofs(&c[2], en, 1, off);
	tex_ofs(&c[3], en, 1, off);
	tri_out(&c[0], &c[1], &c[2], GX_TRI_POINT);
	tri_out(&c[0], &c[2], &c[3], GX_TRI_POINT);
}

void xf_assemble(u32 prim, const xf_vert* v, u32 n)
{
	switch (prim)
	{
	case GX_PRIM_QUADS:
	case GX_PRIM_QUADS2:
		for (u32 i = 0; i + 3 < n; i += 4)
		{
			tri(&v[i], &v[i + 1], &v[i + 2]);
			tri(&v[i], &v[i + 2], &v[i + 3]);
		}
		break;
	case GX_PRIM_TRIS:
		for (u32 i = 0; i + 2 < n; i += 3)
			tri(&v[i], &v[i + 1], &v[i + 2]);
		break;
	case GX_PRIM_STRIP:
		for (u32 i = 2; i < n; i++)
		{
			if (i & 1)
				tri(&v[i - 1], &v[i - 2], &v[i]);
			else
				tri(&v[i - 2], &v[i - 1], &v[i]);
		}
		break;
	case GX_PRIM_FAN:
		for (u32 i = 2; i < n; i++)
			tri(&v[0], &v[i - 1], &v[i]);
		break;
	case GX_PRIM_LINES:
		for (u32 i = 0; i + 1 < n; i += 2)
			line(&v[i], &v[i + 1]);
		break;
	case GX_PRIM_LINESTRIP:
		for (u32 i = 1; i < n; i++)
			line(&v[i - 1], &v[i]);
		break;
	case GX_PRIM_POINTS:
		for (u32 i = 0; i < n; i++)
			point(&v[i]);
		break;
	}
}
