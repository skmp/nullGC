//rasterizer : gx_tri (su space , 1/12 px) -> setup + 32x32 tile bins (setup/ , shared w/ the other renderers) ->
//2x2 quads -> pe (sw_pe.cpp)
//
//coverage , scissor (+ offset) , the fill rule and the integer attribute planes (z , colors , texcoords) are
//setup/setup.h's ; BP_TC_SCALE bit 16 (range bias) and bit 17 (cylindrical wrap) are not
//implemented : cylindrical wrap would interpolate across the s/t seam the short way round , here it's always
//linear
//every quad of a covered 2x2 gets all 4 pixels' attributes (extrapolated outside) , tex lod needs them
//
//binning : a draw's triangles go into 32x32 efb tiles by their scissored bbox , each tile then runs its
//triangles in order (the pixel order per pixel is the submission order , same result as no binning)
//
//fast paths (sw_ds fast , the same bits as the quad loop , checked against it by gx_swfast_test and
//--gx-sw-generic) , chosen per prim :
//  attributes : a quad gets only what its pe / tev reads (z for z test / fog , the color channels a stage
//    input reads , the texcoords the samples made read , tev_get_deps) ; the planes step per quad (the sums gx_px_*
//    multiply out , mod 2^64 / 2^32) , a z or color component w/ both slopes 0 is that value at every pixel
//  coverage : edge values step per pixel (the same 32 bit sums as gx_px_edges) ; a tile rect whose 4 corners
//    are in (w/o wrap : the 64 bit edge values there fit 32 bits , so every pixel's does , they're affine)
//    skips the per pixel test
//  constant shading (sw_cst , tev_flat + constant ras colors) : the tev runs once a prim ; then the quads only
//    need z (z test , fog) , or no quads : spans
//  spans (constant shading , z the same everywhere or unused , and no samples or no early z , so every quad
//    w/ a pixel on a tlines line reaches the tev , counted for sw_cst_tev) : each line of the tile rect is
//    the x range where every edge value is >= its bias (solved in 64 bits , no wrap on the rect) , the
//    whole line when the rect is in , written by sw_pe_span_c . a pixel reads / writes only its own efb
//    words , so the order of pixels in a prim doesn't matter , prims still go in order per tile
#include "sw_int.h"
#include "gc/gx/setup/setup.h"
#include "sw_trace.h"
#include "gc/gx/prof/prf.h"
#include <type_traits>

bool sw_generic;

static gx_rs r_rs;

#define SW_BATCH 256
static gx_prim r_prim[SW_BATCH];
static gx_bins r_bins;
//trace : prims set up in the draw so far , bin batches
static u32 r_nprim, r_batch;

static sw_fp r_f[SW_BATCH];

void sw_raster_setup(const gx_snap* st)
{
	gx_rs_setup(&r_rs, st);
	sw_ds0.ofs_x = r_rs.ofs_x;
	sw_ds0.ofs_y = r_rs.ofs_y;
}

void sw_raster_term()
{
	gx_bins_free(&r_bins);
}

//attributes of the 4 pixels of the quad
static void quad_attr(const gx_prim* p, bool fog, gx_quad* q)
{
	u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
	for (u32 i = 0; i < 4; i++)
	{
		s32 x = q->x + GX_QUAD_PX(i), y = q->y + GX_QUAD_PY(i);
		q->z[i] = gx_px_z(p, x, y);
		for (u32 c = 0; c < ncol; c++)
			for (u32 j = 0; j < 4; j++)
				q->clr[c][i][j] = gx_px_color(p, c, j, x, y);
		for (u32 t = 0; t < ntex; t++)
			gx_px_tc(p, t, x, y, q->tc[t][i]);
	}
	if (fog)
		gx_px_zf(p, q->x, q->y, q->zf);
}

//the draw's fast path inputs (state set up)
void sw_fp_setup()
{
	sw_ds& s = sw_ds0;
	s.tev = sw_tev;
	s.tex = sw_tex;
	s.fast = !sw_generic && !sw_trc && !sw_shade_hook && !gx_prf && !s.pe.z16;
	tev_set_fast(sw_tev, !sw_generic && !gx_prf);
	if (!s.fast)
		return;
	const sw_pe_t& pe = s.pe;
	tev_get_deps(sw_tev, &s.dep);
	s.flat = tev_flat(sw_tev, sw_tex);
	//the rasterized z : read by z tests and fog , and the tev passes it on (but w/ z replace)
	s.zq = pe.zen || pe.fog.type;
	//constant shading : early z , then late z / fog w/ the tev's z (replace) or the rasterized one
	s.zc = (pe.zen && pe.early) || (s.zq && s.dep.zop != 2);
	s.span = s.flat && !(s.dep.tex && pe.zen && pe.early);
}

static void fp_prim(const sw_ds* s, const gx_prim* p, sw_fp* f)
{
	const tev_deps& d_dep = s->dep;
	u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
	u32 need = 0;
	for (u32 c = 0; c < ncol; c++)
		if (d_dep.ras >> c & 1)
			need |= 15u << (c * 4);
	f->cst = 0;
	memset(f->cv, 0, sizeof(f->cv));
	for (u32 c = 0; c < ncol; c++)
		for (u32 j = 0; j < 4; j++)
			if (!(p->c[c][j].sx | p->c[c][j].sy))
			{
				f->cst |= 1u << (c * 4 + j);
				f->cv[c][j] = gx_c_clamp(p->c[c][j].k);
			}
	f->col = need & ~f->cst;
	f->tc = d_dep.tc & ((1u << ntex) - 1);
	f->zc = !(p->z.sx[0] | p->z.sx[1] | p->z.sy[0] | p->z.sy[1]);
	f->zv = gx_z_clamp(gx_s64(p->z.k));
	f->kind = FP_QUAD;
	f->z = s->zq;
	f->zf = s->pe.fog.type != 0;
	if (!s->flat || f->col)
		return;
	//constant shading : the colors a stage reads are constant (ones past ncol are 0 , like the quads')
	f->kind = s->span && (f->zc || !s->zc) ? FP_SPAN : FP_CST;
	f->z = s->zc;
	f->zf = f->zf && d_dep.zop != 2;
	memcpy(f->k.clr, f->cv, sizeof(f->cv));
	f->k.ok = false;
	f->k.zrep = d_dep.zop == 2;
}

//64 bit edge values at (x , y) , what gx_px_edges wraps to 32 bits
static INLINE void edges64(const gx_prim* p, s32 x, s32 y, s64 e[3])
{
	for (u32 k = 0; k < 3; k++)
		e[k] = (s64)p->e[k] + (s64)p->dx[k] * (x - p->x0) + (s64)p->dy[k] * (y - p->y0);
}

//the rect [x0 , x1] x [y0 , y1] : 0 some edge value wraps , 1 no wrap , 2 no wrap and every pixel in
static u32 rect_in(const gx_prim* p, s32 x0, s32 y0, s32 x1, s32 y1)
{
	bool in = true;
	for (u32 c = 0; c < 4; c++)
	{
		s64 e[3];
		edges64(p, c & 1 ? x1 : x0, c & 2 ? y1 : y0, e);
		for (u32 k = 0; k < 3; k++)
		{
			if (e[k] != (s32)e[k])
				return 0;
			in = in && e[k] >= (s64)(p->bias >> k & 1);
		}
	}
	return in ? 2 : 1;
}

static INLINE s64 addw(s64 a, s64 b)
{
	return (s64)((u64)a + (u64)b);
}
static INLINE s32 addw(s32 a, s32 b)
{
	return (s32)((u32)a + (u32)b);
}

//a plane stepped over a rect's quads : v the value at the quad w/o the pixel offsets o
template<class T>
struct fp_pl
{
	T v, row;//this quad , the line's first
	T dx, dy;
	T o[4];
	void set(T k, T sx, T sy, s32 qx, s32 qy)
	{
		typedef typename std::make_unsigned<T>::type U;
		dx = (T)((U)sx * 24);
		dy = (T)((U)sy * 24);
		v = row = (T)((U)k + (U)dx * (U)qx + (U)dy * (U)qy);
	}
};

//what the quads of one prim on one tile need
struct fp_at
{
	fp_pl<s64> z;
	u32 nc;
	struct
	{
		u32 c, j;
		fp_pl<s32> p;
	} col[8];
	u32 nt;
	struct
	{
		u32 t, n;//planes (2 : no divide)
		u32 k[2];
		fp_pl<s64> p[3];
	} tc[8];
};

static INLINE void tc_pl(const gx_pl* l, s32 qx, s32 qy, fp_pl<s64>* o)
{
	s64 sx = gx_s64(l->sx), sy = gx_s64(l->sy);
	o->set(gx_s64(l->k), sx, sy, qx, qy);
	for (u32 i = 0; i < 4; i++)
		o->o[i] = gx_pl_ofs_t(sx, sy, i);
}

//from the quad qx , qy from the prim's first on
static void at_setup(const gx_prim* p, const sw_fp* f, s32 qx, s32 qy, gx_quad* q, fp_at* a)
{
	s64 sx = gx_s64(p->z.sx), sy = gx_s64(p->z.sy);
	a->z.set(gx_s64(p->z.k), sx, sy, qx, qy);
	for (u32 i = 0; i < 4; i++)
	{
		a->z.o[i] = gx_pl_ofs(sx, sy, GX_PL_Z, i);
		q->z[i] = f->z ? f->zv : 0;
	}
	if (f->zf)
		gx_fz_set(q->zf, a->z.v, a->z.o);
	a->nc = a->nt = 0;
	if (f->kind != FP_QUAD)
		return;
	for (u32 c = 0; c < 2; c++)
		for (u32 j = 0; j < 4; j++)
		{
			if (f->cst >> (c * 4 + j) & 1)
				for (u32 i = 0; i < 4; i++)
					q->clr[c][i][j] = f->cv[c][j];
			if (!(f->col >> (c * 4 + j) & 1))
				continue;
			const gx_plc* l = &p->c[c][j];
			a->col[a->nc].c = c;
			a->col[a->nc].j = j;
			fp_pl<s32>* o = &a->col[a->nc++].p;
			o->set(l->k, l->sx, l->sy, qx, qy);
			for (u32 i = 0; i < 4; i++)
				o->o[i] = (s32)gx_pl_ofs(l->sx, l->sy, GX_PL_C, i);
		}
	for (u32 t = 0; t < 8; t++)
	{
		if (!(f->tc >> t & 1))
			continue;
		if (p->flags >> t & GX_PF_TC0)
		{
			memset(q->tc[t], 0, sizeof(q->tc[t]));
			continue;
		}
		u32 n = p->flags >> t & GX_PF_TCA ? 2 : 3;
		a->tc[a->nt].t = t;
		a->tc[a->nt].n = n;
		for (u32 j = 0; j < 2; j++)
			a->tc[a->nt].k[j] = p->tk[j] >> (t * 4) & 15;
		for (u32 j = 0; j < n; j++)
			tc_pl(&p->t[t][j], qx, qy, &a->tc[a->nt].p[j]);
		a->nt++;
	}
}

//the next line of quads
static void at_row(fp_at* a, const sw_fp* f)
{
	auto go = [](auto* p) { p->v = p->row = addw(p->row, p->dy); };
	if (f->z)
		go(&a->z);
	for (u32 k = 0; k < a->nc; k++)
		go(&a->col[k].p);
	for (u32 k = 0; k < a->nt; k++)
		for (u32 j = 0; j < a->tc[k].n; j++)
			go(&a->tc[k].p[j]);
}
static INLINE void at_step(fp_at* a, const sw_fp* f)
{
	if (f->z)
		a->z.v = addw(a->z.v, a->z.dx);
	for (u32 k = 0; k < a->nc; k++)
		a->col[k].p.v = addw(a->col[k].p.v, a->col[k].p.dx);
	for (u32 k = 0; k < a->nt; k++)
		for (u32 j = 0; j < a->tc[k].n; j++)
			a->tc[k].p[j].v = addw(a->tc[k].p[j].v, a->tc[k].p[j].dx);
}

//this quad's attributes (quad_attr's)
static INLINE void quad_attr_fp(const fp_at* a, const sw_fp* f, gx_quad* q)
{
	if (f->z && !f->zc)
		for (u32 i = 0; i < 4; i++)
			q->z[i] = gx_z_clamp(addw(a->z.v, a->z.o[i]));
	if (f->zf && !f->zc)
		gx_fz_set(q->zf, a->z.v, a->z.o);
	for (u32 k = 0; k < a->nc; k++)
	{
		const fp_pl<s32>* p = &a->col[k].p;
		for (u32 i = 0; i < 4; i++)
			q->clr[a->col[k].c][i][a->col[k].j] = gx_c_clamp(addw(p->v, p->o[i]));
	}
	for (u32 k = 0; k < a->nt; k++)
	{
		const auto* c = &a->tc[k];
		s32(*o)[2] = q->tc[c->t];
		if (c->n == 2)
		{
			for (u32 i = 0; i < 4; i++)
			{
				o[i][0] = gx_tc_aff(addw(c->p[0].v, c->p[0].o[i]), c->k[0]);
				o[i][1] = gx_tc_aff(addw(c->p[1].v, c->p[1].o[i]), c->k[1]);
			}
			continue;
		}
		for (u32 i = 0; i < 4; i++)
		{
			s64 qv = addw(c->p[2].v, c->p[2].o[i]);
			u32 e, r = gx_tc_rcp(qv, &e);
			o[i][0] = gx_tc_mul(addw(c->p[0].v, c->p[0].o[i]), qv < 0, r, e, c->k[0]);
			o[i][1] = gx_tc_mul(addw(c->p[1].v, c->p[1].o[i]), qv < 0, r, e, c->k[1]);
		}
	}
}

//FP_QUAD , FP_CST on the rect (x0 , y0 , x1 , y1)
static void tile_quads(const sw_ds* s, const gx_prim* p, const sw_fp* f, sw_cst* k, s32 x0, s32 y0, s32 x1, s32 y1)
{
	bool all = rect_in(p, x0, y0, x1, y1) == 2;
	gx_quad q;
	memset(&q, 0, sizeof(q));
	fp_at at;
	at_setup(p, f, (x0 >> 1) - (p->x0 >> 1), (y0 >> 1) - (p->y0 >> 1), &q, &at);
	for (s32 qy = y0 & ~1; qy <= y1; qy += 2)
	{
		s32 er[3];
		gx_px_edges(p, x0 & ~1, qy, er);
		if (qy > y0)
			at_row(&at, f);
		for (s32 qx = x0 & ~1; qx <= x1; qx += 2, at_step(&at, f))
		{
			s32 e[4][3];
			u32 mask = 0;
			for (u32 i = 0; i < 4; i++)
			{
				s32 px = qx + GX_QUAD_PX(i), py = qy + GX_QUAD_PY(i);
				for (u32 k = 0; k < 3; k++)
					e[i][k] = (s32)((u32)er[k] + (u32)p->dx[k] * GX_QUAD_PX(i) + (u32)p->dy[k] * GX_QUAD_PY(i));
				bool in = px >= x0 && px <= x1 && py >= y0 && py <= y1 && (all || gx_px_in(p, e[i]));
				mask |= (u32)in << i;
			}
			for (u32 k = 0; k < 3; k++)
				er[k] = (s32)((u32)er[k] + (u32)p->dx[k] * 2);
			if (!mask)
				continue;
			q.x = qx;
			q.y = qy;
			q.mask = mask;
			quad_attr_fp(&at, f, &q);
			if (f->kind == FP_QUAD)
				sw_pe_quad_s(s, &q);
			else
				sw_pe_quad_c(s, &q, k);
		}
	}
}

//efb line y has its pixels written (BP_FIELD_MASK : bit 0 even lines , 1 odd)
static INLINE bool line_on(const sw_ds* s, s32 y)
{
	return (s->pe.lines >> (y & 1)) & 1;
}

//the covered pixels of line y in [x0 , x1] (no wrap there) , false : none
static bool span(const gx_prim* p, s32 y, s32 x0, s32 x1, s32* l, s32* r)
{
	s64 e[3];
	edges64(p, x0, y, e);
	s64 a = x0, b = x1;
	for (u32 k = 0; k < 3; k++)
	{
		//e + d t >= bias , t = x - x0 >= 0 : d t >= m
		s64 d = p->dx[k], m = (s64)(p->bias >> k & 1) - e[k];
		if (m <= 0)
		{
			//in at x0 , d < 0 : t <= -m / -d
			if (d < 0)
			{
				s64 t = x0 + -m / -d;
				b = t < b ? t : b;
			}
		}
		else
		{
			if (d <= 0)
				return false;
			s64 t = x0 + (m + d - 1) / d;
			a = t > a ? t : a;
		}
	}
	*l = (s32)a;
	*r = (s32)b;
	return a <= b;
}

//the deferred queue (sw_par.cpp) : p has a pixel on a line of lines (sw_pe_t tlines) : 1 yes , 0 no , -1 not
//known (edge values wrap on the bbox) . covered pixels on tlines lines are what reaches the tev w/o early z
s32 sw_prim_covered(const gx_prim* p, u32 lines)
{
	if (!rect_in(p, p->x0, p->y0, p->x1, p->y1))
		return -1;
	for (s32 y = p->y0; y <= p->y1; y++)
	{
		s32 l, r;
		if ((lines >> (y & 1)) & 1 && span(p, y, p->x0, p->x1, &l, &r))
			return 1;
	}
	return 0;
}

//FP_SPAN on the rect (x0 , y0 , x1 , y1)
static void tile_spans(const sw_ds* s, const gx_prim* p, const sw_fp* f, sw_cst* k, s32 x0, s32 y0, s32 x1, s32 y1)
{
	u32 in = rect_in(p, x0, y0, x1, y1);
	if (!in)
	{
		tile_quads(s, p, f, k, x0, y0, x1, y1);
		return;
	}
	//a constant plane , every quad's the same
	u32 zf = gx_z_clamp(addw(gx_s64(p->z.k), (s64)0x4000));
	const sw_pe_t& pe = s->pe;
	for (s32 qy = y0 & ~1; qy <= y1; qy += 2)
	{
		s32 l[2], r[2];
		bool any = false;
		for (u32 i = 0; i < 2; i++)
		{
			s32 y = qy + (s32)i;
			bool cv = y >= y0 && y <= y1;
			if (cv && in == 2)
			{
				l[i] = x0;
				r[i] = x1;
			}
			else if (!cv || !span(p, y, x0, x1, &l[i], &r[i]))
			{
				l[i] = 1;
				r[i] = 0;
			}
			//the bounding box counts the coverage on any line , the lines w/o tev runs go no further
			if (pe.bb_cov && l[i] <= r[i])
				sw_bb_acc.add(l[i], r[i], y, y);
			if (!((pe.tlines >> (y & 1)) & 1))
			{
				l[i] = 1;
				r[i] = 0;
			}
			any |= l[i] <= r[i];
		}
		if (!any)
			continue;
		//the quads of the 2 lines that reach the tev (as many as sw_cst_tev needs)
		u32 n = 0;
		for (u32 i = 0; i < 2; i++)
			if (l[i] <= r[i])
				n += (u32)((r[i] >> 1) - (l[i] >> 1) + 1);
		if (l[0] <= r[0] && l[1] <= r[1])
		{
			s32 a = (l[0] > l[1] ? l[0] : l[1]) >> 1, b = (r[0] < r[1] ? r[0] : r[1]) >> 1;
			n -= a <= b ? (u32)(b - a + 1) : 0;
		}
		for (u32 i = 0; i < n && i < 2; i++)
			sw_cst_tev(s, k);
		for (u32 i = 0; i < 2; i++)
			if (l[i] <= r[i])
				sw_pe_span_c(s, qy + (s32)i, l[i], r[i], f->zv, zf, k, line_on(s, qy + (s32)i));
	}
}

//the part of prim p inside the tile [tx0 , tx1] x [ty0 , ty1] , fast paths
static void tri_tile_fp(const sw_ds* s, const gx_prim* p, const sw_fp* f, sw_cst* k, s32 tx0, s32 ty0, s32 tx1, s32 ty1)
{
	s32 x0 = p->x0 > tx0 ? p->x0 : tx0, x1 = p->x1 < tx1 ? p->x1 : tx1;
	s32 y0 = p->y0 > ty0 ? p->y0 : ty0, y1 = p->y1 < ty1 ? p->y1 : ty1;
	if (x0 > x1 || y0 > y1)
		return;
	k->n = 0;
	if (f->kind == FP_SPAN)
		tile_spans(s, p, f, k, x0, y0, x1, y1);
	else
		tile_quads(s, p, f, k, x0, y0, x1, y1);
}

//multisampling (rgb565_z16 + BP_GENMODE bit 9 , measured , docs/hw/GX_PIXEL.md) : the samples of pixel (px , py) prim p
//covers , e its center's edge values . a sample (sw_pe_t aa_pos) is covered when the prim holds it (the top left
//rule) and visits the pixel : covers a 1/12 grid point (gx , gy) of it , each in lo .. 11 , lo 0 for an odd coordinate ,
//1 for an even one . a covered sample in that window is such a point ; outside it (the window does not hold the sample)
//the grid is searched . exact for samples in the window , approximate outside it (the hw covers some more there)
static INLINE bool aa_in(const gx_prim* p, const s32 e[3], s32 sx, s32 sy)
{
	s32 v[3];
	for (u32 k = 0; k < 3; k++)
		v[k] = (s32)((u32)e[k] + (u32)(p->dx[k] / GX_SU_ONE) * (u32)(sx - GX_SU_HALF) + (u32)(p->dy[k] / GX_SU_ONE) * (u32)(sy - GX_SU_HALF));
	return gx_px_in(p, v);
}

static u32 aa_cover(const sw_pe_t& pe, const gx_prim* p, s32 px, s32 py, const s32 e[3])
{
	const s8(*sp)[2] = pe.aa_pos[(px & 1) | (py & 1) << 1];
	s32 lx = px & 1 ? 0 : 1, ly = py & 1 ? 0 : 1;
	u32 m = 0;
	bool vis = false;
	for (u32 k = 0; k < 3; k++)
		if (aa_in(p, e, sp[k][0], sp[k][1]))
		{
			m |= 1u << k;
			vis = vis || (sp[k][0] >= lx && sp[k][0] <= 11 && sp[k][1] >= ly && sp[k][1] <= 11);
		}
	for (s32 gy = ly; m && !vis && gy <= 11; gy++)
		for (s32 gx = lx; !vis && gx <= 11; gx++)
			vis = aa_in(p, e, gx, gy);
	return vis ? m : 0;
}

//the part of prim p inside the tile [tx0 , tx1] x [ty0 , ty1]
static void tri_tile(const sw_ds* s, const gx_prim* p, s32 tx0, s32 ty0, s32 tx1, s32 ty1)
{
	s32 x0 = p->x0 > tx0 ? p->x0 : tx0, x1 = p->x1 < tx1 ? p->x1 : tx1;
	s32 y0 = p->y0 > ty0 ? p->y0 : ty0, y1 = p->y1 < ty1 ? p->y1 : ty1;
	if (x0 > x1 || y0 > y1)
		return;
	gx_quad q;
	memset(&q, 0, sizeof(q));
	for (s32 qy = y0 & ~1; qy <= y1; qy += 2)
		for (s32 qx = x0 & ~1; qx <= x1; qx += 2)
		{
			s32 e[4][3];
			u32 mask = 0, sm = 0;
			for (u32 i = 0; i < 4; i++)
			{
				s32 px = qx + GX_QUAD_PX(i), py = qy + GX_QUAD_PY(i);
				gx_px_edges(p, px, py, e[i]);
				bool box = px >= x0 && px <= x1 && py >= y0 && py <= y1;
				if (s->pe.aa)
				{
					u32 c = box ? aa_cover(s->pe, p, px, py, e[i]) : 0;
					sm |= c << (3 * i);
					mask |= (u32)(c != 0) << i;
					continue;
				}
				mask |= (u32)(box && gx_px_in(p, e[i])) << i;
			}
			if (!mask)
				continue;
			q.x = qx;
			q.y = qy;
			q.mask = mask;
			q.sm = sm;
			quad_attr(p, s->pe.fog.type != 0, &q);
			if (sw_trc)
				sw_trc_quad(&q);
			else if (gx_prf)
				gx_prf_quad(&q);
			else
				sw_pe_quad_s(s, &q);
		}
}

void sw_raster_tile(const gx_prim* p, u32 tile)
{
	s32 tx0 = (s32)(tile % GX_TILES_X) * GX_TILE, ty0 = (s32)(tile / GX_TILES_X) * GX_TILE;
	sw_fp_setup();
	if (sw_ds0.fast)
	{
		sw_fp f;
		fp_prim(&sw_ds0, p, &f);
		tri_tile_fp(&sw_ds0, p, &f, &f.k, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
	}
	else
		tri_tile(&sw_ds0, p, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
}

bool sw_prim(const gx_tri* t, gx_prim* p, sw_fp* f)
{
	if (!gx_prim_setup(&r_rs, t, p))
		return false;
	if (sw_ds0.fast)
		fp_prim(&sw_ds0, p, f);
	return true;
}

//the tile's sw_cst is the caller's : the memo (k ok) is per tile here , the serial path keeps it for the prim's
//other tiles , the same values (tev_shade of the same quad)
void sw_tile_prim(const sw_ds* s, const gx_prim* p, const sw_fp* f, sw_cst* k, s32 tx0, s32 ty0)
{
	if (s->fast)
		tri_tile_fp(s, p, f, k, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
	else
		tri_tile(s, p, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
}

static void raster_batch(const gx_tri* t, u32 n)
{
	u32 m = 0;
	u64 c0 = gx_prf ? gx_prf_clk() : 0;
	for (u32 i = 0; i < n; i++)
		m += gx_prim_setup(&r_rs, &t[i], &r_prim[m]);
	if (gx_prf)
		gx_prf_prim(r_prim, m, gx_prf_clk() - c0);
	if (!m || !gx_bin(&r_bins, r_prim, m))
		return;
	const sw_ds* s = &sw_ds0;
	if (s->fast)
		for (u32 i = 0; i < m; i++)
			fp_prim(s, &r_prim[i], &r_f[i]);
	for (u32 b = r_bins.lo; b <= r_bins.hi; b++)
	{
		s32 tx0 = (s32)(b % GX_TILES_X) * GX_TILE, ty0 = (s32)(b / GX_TILES_X) * GX_TILE;
		const u32* l = r_bins.idx + r_bins.start[b];
		if (sw_trc && r_bins.count[b])
			sw_trc_tile(b, r_bins.count[b], r_batch);
		for (u32 j = 0; j < r_bins.count[b]; j++)
		{
			if (sw_trc)
				sw_trc_prim(r_nprim + l[j], &r_prim[l[j]], tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
			if (s->fast)
				tri_tile_fp(s, &r_prim[l[j]], &r_f[l[j]], &r_f[l[j]].k, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
			else
				tri_tile(s, &r_prim[l[j]], tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
		}
	}
	r_nprim += m;
	r_batch++;
}

void sw_raster(const gx_tri* t, u32 n)
{
	if (gx_rs_empty(&r_rs))
		return;
	sw_fp_setup();
	r_nprim = r_batch = 0;
	while (n)
	{
		//the profiler : a triangle at a time , the order the fpga draws in
		u32 b = gx_prf ? 1 : SW_BATCH, k = n < b ? n : b;
		raster_batch(t, k);
		t += k;
		n -= k;
	}
}
