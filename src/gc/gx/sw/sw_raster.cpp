//rasterizer : gx_tri (su space , 12.4) -> 32x32 tile bins -> 2x2 quads -> pe (sw_pe.cpp)
//
//coverage : integer edge functions at pixel centers (px * 16 + 8 , the su pixel px covers [px , px+1)) ,
//top left fill rule : a center exactly on an edge is in if the edge is a top edge (horizontal , the
//triangle below it) or a left edge (the triangle right of it) , y grows down . both windings are drawn
//scissor : BP_SCISSOR_TL/BR (su pixels , +342 bias , inclusive) , compared before the offset ,
//efb pixel = su pixel - 2 * BP_SCISSOR_OFS (x bits 0-9 , y bits 10-19 , units of 2 pixels , 171 = none)
//
//attributes from the exact edge values e0..e2 (barycentrics e_k / area) , in f64 , then rounded :
//  z : linear in screen space (window z) , rounded to nearest , clamped to 24 bits
//  colors , texcoords : perspective correct , weights e_k / w_k , colors rounded to nearest 0-255 ,
//  texcoords s/q , t/q (the per pixel divide) * BP_TC_SCALE size (bits 0-15 + 1) as f32 texels
//  BP_TC_SCALE bit 16 (range bias) and bit 17 (cylindrical wrap) are not implemented : the bias only
//  matters for the hw's fixed point texcoords (f64 here) , cylindrical wrap would interpolate across the
//  s/t seam the short way round , here it's always linear
//  a0 + p1 (a1 - a0) + p2 (a2 - a0) , so a flat attribute comes out exact
//every quad of a covered 2x2 gets all 4 pixels' attributes (extrapolated outside) , tex lod needs them
//
//binning : a draw's triangles go into 32x32 efb tiles by their scissored bbox , each tile then runs its
//triangles in order (the pixel order per pixel is the submission order , same result as no binning)
#include "sw_int.h"

s32 sw_ofs_x, sw_ofs_y;

static s32 sc_x0, sc_y0, sc_x1, sc_y1;//efb scissor , inclusive
static u32 r_ntex, r_ncol;
static f64 r_tcs[8][2];

struct sw_setup
{
	s64 area;
	s64 ea[3], eb[3];//edge k (opposite vertex k) : e = ea (sx - ax) + eb (sy - ay)
	s32 ax[3], ay[3];
	s64 bias[3];//0 top/left edge , -1 else
	s32 px0, py0, px1, py1;//pixel bbox in the scissor , inclusive
	const gx_svtx* v[3];
	f64 iw[3];
};

#define SW_BATCH 256
static sw_setup r_tri[SW_BATCH];
static u16 r_bin[SW_TILES_X * SW_TILES_Y][SW_BATCH];
static u32 r_binn[SW_TILES_X * SW_TILES_Y];

void sw_raster_setup(const gx_snap* st)
{
	const u32* bp = st->bp;
	sw_ofs_x = (s32)(bp[BP_SCISSOR_OFS] & 0x3FF) * 2;
	sw_ofs_y = (s32)((bp[BP_SCISSOR_OFS] >> 10) & 0x3FF) * 2;
	sc_y0 = (s32)(bp[BP_SCISSOR_TL] & 0x7FF) - sw_ofs_y;
	sc_x0 = (s32)((bp[BP_SCISSOR_TL] >> 12) & 0x7FF) - sw_ofs_x;
	sc_y1 = (s32)(bp[BP_SCISSOR_BR] & 0x7FF) - sw_ofs_y;
	sc_x1 = (s32)((bp[BP_SCISSOR_BR] >> 12) & 0x7FF) - sw_ofs_x;
	if (sc_x0 < 0)
		sc_x0 = 0;
	if (sc_y0 < 0)
		sc_y0 = 0;
	if (sc_x1 > SW_EFB_W - 1)
		sc_x1 = SW_EFB_W - 1;
	if (sc_y1 > SW_EFB_H - 1)
		sc_y1 = SW_EFB_H - 1;
	r_ntex = bp[BP_GENMODE] & 15;
	if (r_ntex > 8)
		r_ntex = 8;
	r_ncol = (bp[BP_GENMODE] >> 4) & 7;
	if (r_ncol > 2)
		r_ncol = 2;
	for (u32 i = 0; i < 8; i++)
	{
		r_tcs[i][0] = (f64)((bp[BP_TC_SCALE + i * 2] & 0xFFFF) + 1);
		r_tcs[i][1] = (f64)((bp[BP_TC_SCALE + i * 2 + 1] & 0xFFFF) + 1);
	}
}

//false : nothing to draw
static bool tri_setup(sw_setup* s, const gx_tri* t)
{
	s32 x[3], y[3];
	const gx_svtx* v[3] = { &t->v[0], &t->v[1], &t->v[2] };
	for (u32 i = 0; i < 3; i++)
	{
		x[i] = v[i]->x - sw_ofs_x * GX_SU_ONE;
		y[i] = v[i]->y - sw_ofs_y * GX_SU_ONE;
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
	s->area = area;
	s32 mx0 = x[0], mx1 = x[0], my0 = y[0], my1 = y[0];
	for (u32 k = 0; k < 3; k++)
	{
		u32 a = (k + 1) % 3, b = (k + 2) % 3;
		s32 dx = x[b] - x[a], dy = y[b] - y[a];
		s->ea[k] = -dy;
		s->eb[k] = dx;
		s->ax[k] = x[a];
		s->ay[k] = y[a];
		s->bias[k] = (dy < 0 || (dy == 0 && dx > 0)) ? 0 : -1;
		s->v[k] = v[k];
		f64 w = v[k]->w;
		s->iw[k] = w > 0 ? 1.0 / w : 0;
		mx0 = x[k] < mx0 ? x[k] : mx0;
		mx1 = x[k] > mx1 ? x[k] : mx1;
		my0 = y[k] < my0 ? y[k] : my0;
		my1 = y[k] > my1 ? y[k] : my1;
	}
	//pixels whose center (p * 16 + 8) can be in [min , max]
	s32 px0 = (mx0 - 8 + 15) >> 4, px1 = (mx1 - 8) >> 4;
	s32 py0 = (my0 - 8 + 15) >> 4, py1 = (my1 - 8) >> 4;
	s->px0 = px0 > sc_x0 ? px0 : sc_x0;
	s->py0 = py0 > sc_y0 ? py0 : sc_y0;
	s->px1 = px1 < sc_x1 ? px1 : sc_x1;
	s->py1 = py1 < sc_y1 ? py1 : sc_y1;
	return s->px0 <= s->px1 && s->py0 <= s->py1;
}

static INLINE s64 edge(const sw_setup* s, u32 k, s32 sx, s32 sy)
{
	return s->ea[k] * (sx - s->ax[k]) + s->eb[k] * (sy - s->ay[k]);
}

static INLINE f64 lerp3(f64 a0, f64 a1, f64 a2, f64 p1, f64 p2)
{
	return a0 + p1 * (a1 - a0) + p2 * (a2 - a0);
}

//attributes of the 4 pixels of the quad at (qx , qy)
static void quad_attr(const sw_setup* s, gx_quad* q, const s64 e[4][3])
{
	const gx_svtx *v0 = s->v[0], *v1 = s->v[1], *v2 = s->v[2];
	f64 ia = 1.0 / (f64)s->area;
	for (u32 i = 0; i < 4; i++)
	{
		f64 e0 = (f64)e[i][0], e1 = (f64)e[i][1], e2 = (f64)e[i][2];
		f64 l1 = e1 * ia, l2 = e2 * ia;
		f64 z = lerp3(v0->z, v1->z, v2->z, l1, l2);
		//nan -> 0
		z = !(z > 0) ? 0 : z > 16777215.0 ? 16777215.0
		                                  : z;
		q->z[i] = (u32)(z + 0.5);
		//perspective weights , the linear ones when w is missing / extrapolation flips the sign
		f64 b0 = e0 * s->iw[0], b1 = e1 * s->iw[1], b2 = e2 * s->iw[2];
		f64 den = b0 + b1 + b2;
		f64 p1 = l1, p2 = l2;
		if (den > 0 && s->iw[0] > 0 && s->iw[1] > 0 && s->iw[2] > 0)
		{
			p1 = b1 / den;
			p2 = b2 / den;
		}
		for (u32 c = 0; c < r_ncol; c++)
			for (u32 j = 0; j < 4; j++)
			{
				f64 a = lerp3(v0->clr[c][j], v1->clr[c][j], v2->clr[c][j], p1, p2);
				s32 r = !(a > 0) ? 0 : a >= 255 ? 255
				                                : (s32)(a + 0.5);
				q->clr[c][i][j] = r;
			}
		for (u32 t = 0; t < r_ntex; t++)
		{
			f64 sq = lerp3(v0->tex[t][0], v1->tex[t][0], v2->tex[t][0], p1, p2);
			f64 tq = lerp3(v0->tex[t][1], v1->tex[t][1], v2->tex[t][1], p1, p2);
			f64 qq = lerp3(v0->tex[t][2], v1->tex[t][2], v2->tex[t][2], p1, p2);
			if (qq != 0)
			{
				q->tc[t][i][0] = (f32)(sq / qq * r_tcs[t][0]);
				q->tc[t][i][1] = (f32)(tq / qq * r_tcs[t][1]);
			}
			else
			{
				q->tc[t][i][0] = 0;
				q->tc[t][i][1] = 0;
			}
		}
	}
}

//the part of tri s inside the tile [tx0 , tx1] x [ty0 , ty1]
static void tri_tile(const sw_setup* s, s32 tx0, s32 ty0, s32 tx1, s32 ty1)
{
	s32 x0 = s->px0 > tx0 ? s->px0 : tx0, x1 = s->px1 < tx1 ? s->px1 : tx1;
	s32 y0 = s->py0 > ty0 ? s->py0 : ty0, y1 = s->py1 < ty1 ? s->py1 : ty1;
	if (x0 > x1 || y0 > y1)
		return;
	gx_quad q;
	memset(&q, 0, sizeof(q));
	for (s32 qy = y0 & ~1; qy <= y1; qy += 2)
		for (s32 qx = x0 & ~1; qx <= x1; qx += 2)
		{
			s64 e[4][3];
			u32 mask = 0;
			for (u32 i = 0; i < 4; i++)
			{
				s32 px = qx + GX_QUAD_PX(i), py = qy + GX_QUAD_PY(i);
				s32 sx = px * GX_SU_ONE + GX_SU_ONE / 2, sy = py * GX_SU_ONE + GX_SU_ONE / 2;
				bool in = px >= x0 && px <= x1 && py >= y0 && py <= y1;
				for (u32 k = 0; k < 3; k++)
				{
					e[i][k] = edge(s, k, sx, sy);
					in = in && e[i][k] + s->bias[k] >= 0;
				}
				mask |= (u32)in << i;
			}
			if (!mask)
				continue;
			q.x = qx;
			q.y = qy;
			q.mask = mask;
			quad_attr(s, &q, e);
			sw_pe_quad(&q);
		}
}

static void raster_batch(const gx_tri* t, u32 n)
{
	memset(r_binn, 0, sizeof(r_binn));
	s32 tlo = SW_TILES_X * SW_TILES_Y, thi = -1;
	for (u32 i = 0; i < n; i++)
	{
		sw_setup* s = &r_tri[i];
		if (!tri_setup(s, &t[i]))
			continue;
		for (s32 ty = s->py0 / SW_TILE; ty <= s->py1 / SW_TILE; ty++)
			for (s32 tx = s->px0 / SW_TILE; tx <= s->px1 / SW_TILE; tx++)
			{
				s32 b = ty * SW_TILES_X + tx;
				r_bin[b][r_binn[b]++] = (u16)i;
				tlo = b < tlo ? b : tlo;
				thi = b > thi ? b : thi;
			}
	}
	for (s32 b = tlo; b <= thi; b++)
	{
		s32 tx0 = (b % SW_TILES_X) * SW_TILE, ty0 = (b / SW_TILES_X) * SW_TILE;
		for (u32 j = 0; j < r_binn[b]; j++)
			tri_tile(&r_tri[r_bin[b][j]], tx0, ty0, tx0 + SW_TILE - 1, ty0 + SW_TILE - 1);
	}
}

void sw_raster(const gx_tri* t, u32 n)
{
	if (sc_x0 > sc_x1 || sc_y0 > sc_y1)
		return;
	while (n)
	{
		u32 k = n < SW_BATCH ? n : SW_BATCH;
		raster_batch(t, k);
		t += k;
		n -= k;
	}
}
