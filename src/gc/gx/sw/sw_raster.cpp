//rasterizer : gx_tri (su space , 12.4) -> setup + 32x32 tile bins (setup/ , shared w/ the other renderers) ->
//2x2 quads -> pe (sw_pe.cpp)
//
//coverage , scissor (+ offset) , the fill rule and the integer attribute model (z , perspective correct colors
//and texcoords) are setup/setup.h's ; BP_TC_SCALE bit 16 (range bias) and bit 17 (cylindrical wrap) are not
//implemented : cylindrical wrap would interpolate across the s/t seam the short way round , here it's always
//linear
//every quad of a covered 2x2 gets all 4 pixels' attributes (extrapolated outside) , tex lod needs them
//
//binning : a draw's triangles go into 32x32 efb tiles by their scissored bbox , each tile then runs its
//triangles in order (the pixel order per pixel is the submission order , same result as no binning)
#include "sw_int.h"
#include "gc/gx/setup/setup.h"
#include "sw_trace.h"

s32 sw_ofs_x, sw_ofs_y;

static gx_rs r_rs;

#define SW_BATCH 256
static gx_prim r_prim[SW_BATCH];
static gx_bins r_bins;
//trace : prims set up in the draw so far , bin batches
static u32 r_nprim, r_batch;

void sw_raster_setup(const gx_snap* st)
{
	gx_rs_setup(&r_rs, st);
	sw_ofs_x = r_rs.ofs_x;
	sw_ofs_y = r_rs.ofs_y;
}

void sw_raster_term()
{
	gx_bins_free(&r_bins);
}

//attributes of the 4 pixels of the quad
static void quad_attr(const gx_prim* p, gx_quad* q, const s32 e[4][3])
{
	u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
	for (u32 i = 0; i < 4; i++)
	{
		q->z[i] = gx_px_z(p, e[i]);
		s32 bn[3];
		s32 d = gx_px_weights(p, e[i], bn);
		for (u32 c = 0; c < ncol; c++)
			for (u32 j = 0; j < 4; j++)
				q->clr[c][i][j] = gx_px_color(p->c[c][j], bn, d);
		for (u32 t = 0; t < ntex; t++)
		{
			if (p->flags & (GX_PF_TC0 << t))
				q->tc[t][i][0] = q->tc[t][i][1] = 0;
			else
				gx_px_tc(p->t[t], bn, p->tsh >> (t * 4) & 15, q->tc[t][i]);
		}
	}
}

//the part of prim p inside the tile [tx0 , tx1] x [ty0 , ty1]
static void tri_tile(const gx_prim* p, s32 tx0, s32 ty0, s32 tx1, s32 ty1)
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
			u32 mask = 0;
			for (u32 i = 0; i < 4; i++)
			{
				s32 px = qx + GX_QUAD_PX(i), py = qy + GX_QUAD_PY(i);
				gx_px_edges(p, px, py, e[i]);
				bool in = px >= x0 && px <= x1 && py >= y0 && py <= y1 && gx_px_in(p, e[i]);
				mask |= (u32)in << i;
			}
			if (!mask)
				continue;
			q.x = qx;
			q.y = qy;
			q.mask = mask;
			quad_attr(p, &q, e);
			if (sw_trc)
				sw_trc_quad(&q);
			else
				sw_pe_quad(&q);
		}
}

void sw_raster_tile(const gx_prim* p, u32 tile)
{
	s32 tx0 = (s32)(tile % GX_TILES_X) * GX_TILE, ty0 = (s32)(tile / GX_TILES_X) * GX_TILE;
	tri_tile(p, tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
}

static void raster_batch(const gx_tri* t, u32 n)
{
	u32 m = 0;
	for (u32 i = 0; i < n; i++)
		m += gx_prim_setup(&r_rs, &t[i], &r_prim[m]);
	if (!m || !gx_bin(&r_bins, r_prim, m))
		return;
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
			tri_tile(&r_prim[l[j]], tx0, ty0, tx0 + GX_TILE - 1, ty0 + GX_TILE - 1);
		}
	}
	r_nprim += m;
	r_batch++;
}

void sw_raster(const gx_tri* t, u32 n)
{
	if (gx_rs_empty(&r_rs))
		return;
	r_nprim = r_batch = 0;
	while (n)
	{
		u32 k = n < SW_BATCH ? n : SW_BATCH;
		raster_batch(t, k);
		t += k;
		n -= k;
	}
}
