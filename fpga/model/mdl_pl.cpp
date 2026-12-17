//plane evaluation : the isp's row walker (edges , z) and the tsp's attribute unit (z , colors , texcoords , the divide) .
//the bits of gx_px_edges / gx_px_z / gx_px_color / gx_px_tc (setup.h) , structured like the rtl : products only where a
//prim starts in a tile and in the divide , adders from there on (mdl_num.h counts) . widths : edges 32 , z 48 (the
//covered pixels fit , the rest wraps) , colors 32 , texcoords 64 (the lod needs the uncovered pixels of a quad too , on a
//sliver those are up to 2^60)
#include "mdl.h"
#include "gc/gx/setup/rcp.h"

mdl_mstat mdl_ms;

//a plane from the prim's first quad to quad (i , j) from it : k + 24 i Sx + 24 j Sy . 3 i fits 12 bits
static void pl_start(mdl_pi* o, u32 unit, u64 k, u64 sx, u64 sy, s32 i, s32 j, u32 w)
{
	o->v = k + (mulw(unit, sx, w, i * 3, 12) << 3) + (mulw(unit, sy, w, j * 3, 12) << 3);
	o->dx = (sx + (sx << 1)) << 3;
	o->dy = (sy + (sy << 1)) << 3;
}
//z , color : +-6 , the slopes cut to c bits
static void pl_ofs(mdl_pi* o, u64 sx, u64 sy, u32 c)
{
	u64 m = ~(u64)0 << c, x = sx & m, y = sy & m;
	x = (x + (x << 1)) << 1;
	y = (y + (y << 1)) << 1;
	for (u32 i = 0; i < 4; i++)
		o->o[i] = ((i & 1 ? x : 0 - x) + (i & 2 ? y : 0 - y)) & ~(u64)0x3FFF;
}
//texcoords : + 12 from the even pixel
static void pl_ofs_t(mdl_pi* o, u64 sx, u64 sy)
{
	u64 x = (sx + (sx << 1)) << 2, y = (sy + (sy << 1)) << 2;
	for (u32 i = 0; i < 4; i++)
		o->o[i] = ((i & 1 ? x : 0) + (i & 2 ? y : 0)) & ~(u64)0x3FFF;
}

static INLINE u64 u64_of(const u32 v[2])
{
	return (u64)v[1] << 32 | v[0];
}

void mdl_walk_start(mdl_walk* w, const gx_prim* p, s32 X0, s32 y)
{
	s32 ox = X0 - p->x0, oy = y - p->y0;
	for (u32 k = 0; k < 3; k++)
	{
		w->dx[k] = (u32)p->dx[k];
		w->dy[k] = (u32)p->dy[k];
		//the steps are 12 times a delta : 17 bits w/o the 2 zeros
		w->e[k] = (u32)p->e[k] + ((u32)mul(MU_ISP, p->dx[k] >> 2, 17, ox, 11) << 2) + ((u32)mul(MU_ISP, p->dy[k] >> 2, 17, oy, 11) << 2);
	}
	u64 sx = u64_of(p->z.sx), sy = u64_of(p->z.sy);
	pl_start(&w->z, MU_ISP, u64_of(p->z.k), sx, sy, (X0 >> 1) - (p->x0 >> 1), (y >> 1) - (p->y0 >> 1), MDL_ZW);
	pl_ofs(&w->z, sx, sy, GX_PL_Z);
	w->y = y;
}

u32 mdl_walk_row(const mdl_walk* w, const gx_prim* p, u32 z[32])
{
	u32 e[3] = { w->e[0], w->e[1], w->e[2] }, m = 0;
	u64 v = w->z.v;
	for (u32 x = 0; x < 32; x++)
	{
		bool in = true;
		for (u32 k = 0; k < 3; k++)
		{
			in = in && (s32)e[k] >= (s32)(p->bias >> k & 1);
			e[k] += w->dx[k];
		}
		m |= (u32)in << x;
		z[x] = gx_z_clamp(mdl_sx(v + w->z.o[(x & 1) | (w->y & 1) << 1], MDL_ZW));
		if (x & 1)
			v += w->z.dx;
	}
	return m;
}

void mdl_walk_next(mdl_walk* w)
{
	for (u32 k = 0; k < 3; k++)
		w->e[k] += w->dy[k];
	if (w->y & 1)
		w->z.v += w->z.dy;
	w->y++;
}

void mdl_att_start(mdl_att* a, const gx_prim* p, s32 X0, s32 Y0)
{
	s32 i = (X0 >> 1) - (p->x0 >> 1), j = (Y0 >> 1) - (p->y0 >> 1);
	a->ncol = (p->flags >> GX_PF_NCOL_SH) & 3;
	a->ntex = p->flags & GX_PF_NTEX;
	u64 sx = u64_of(p->z.sx), sy = u64_of(p->z.sy);
	pl_start(&a->z, MU_ATT, u64_of(p->z.k), sx, sy, i, j, MDL_ZW);
	pl_ofs(&a->z, sx, sy, GX_PL_Z);
	for (u32 c = 0; c < a->ncol; c++)
		for (u32 k = 0; k < 4; k++)
		{
			const gx_plc* l = &p->c[c][k];
			sx = (u64)(s64)l->sx;
			sy = (u64)(s64)l->sy;
			pl_start(&a->c[c][k], MU_ATT, (u64)(s64)l->k, sx, sy, i, j, 32);
			pl_ofs(&a->c[c][k], sx, sy, GX_PL_C);
		}
	for (u32 t = 0; t < a->ntex; t++)
	{
		if (p->flags & (GX_PF_TC0 << t))
			continue;
		for (u32 k = 0; k < (p->flags & (GX_PF_TCA << t) ? 2u : 3u); k++)
		{
			sx = u64_of(p->t[t][k].sx);
			sy = u64_of(p->t[t][k].sy);
			pl_start(&a->t[t][k], MU_ATT, u64_of(p->t[t][k].k), sx, sy, i, j, 64);
			pl_ofs_t(&a->t[t][k], sx, sy);
		}
	}
}

//v n , n 4 bits : 3 adders
static INLINE u64 mul4(u64 v, u32 n)
{
	return (n & 1 ? v : 0) + (n & 2 ? v << 1 : 0) + (n & 4 ? v << 2 : 0) + (n & 8 ? v << 3 : 0);
}
//the quad's value , w/o the pixel offsets
static INLINE u64 pl_quad(const mdl_pi* l, u32 qx, u32 qy)
{
	return l->v + mul4(l->dx, qx) + mul4(l->dy, qy);
}

//gx_rcp_px : a 32 entry table (13 + 8 bits) , 3 products (8x7 , 21x13 , 23x13)
u32 mdl_rcp21(u32 q)
{
	const u16* s = gx_rcp_px_tab[q >> 15 & 31];
	u32 g = (s[0] * 128u - (u32)mul(MU_DIV, s[1], -8, q >> 8 & 127, -7)) >> 7;
	s64 c = (((s64)1 << 34) - 1 - mul(MU_DIV, q, -21, g, -13)) >> 11;
	return (u32)(mul(MU_DIV, c, -23, g, -13) >> 14);
}

//(s r) >> 19 : s 50 bits signed , r 21 , in two 27x27
static INLINE s64 mul_sr(s64 s, u32 r)
{
	return (s64)((u64)mul(MU_DIV, s >> 26, 24, r, -21) << 7) + (mul(MU_DIV, s & 0x3FFFFFF, -26, r, -21) >> 19);
}

void mdl_att_quad(const mdl_att* a, const gx_prim* p, u32 qx, u32 qy, u32 mask, gx_quad* q)
{
	u64 v = pl_quad(&a->z, qx, qy);
	for (u32 i = 0; i < 4; i++)
		q->z[i] = gx_z_clamp(mdl_sx(v + a->z.o[i], MDL_ZW));
	gx_fz_set(q->zf, (s64)v, (const s64*)a->z.o);
	for (u32 c = 0; c < a->ncol; c++)
		for (u32 k = 0; k < 4; k++)
		{
			u32 cv = (u32)pl_quad(&a->c[c][k], qx, qy);
			for (u32 i = 0; i < 4; i++)
				q->clr[c][i][k] = gx_c_clamp((s32)(cv + (u32)a->c[c][k].o[i]));
		}
	for (u32 t = 0; t < a->ntex; t++)
	{
		if (p->flags & (GX_PF_TC0 << t))
		{
			memset(q->tc[t], 0, sizeof(q->tc[t]));
			continue;
		}
		bool aff = p->flags & (GX_PF_TCA << t);
		u64 b[3] = { pl_quad(&a->t[t][0], qx, qy), pl_quad(&a->t[t][1], qx, qy), aff ? 0 : pl_quad(&a->t[t][2], qx, qy) };
		for (u32 i = 0; i < 4; i++)
		{
			s64 d = aff ? 0 : (s64)(b[2] + a->t[t][2].o[i]) >> 14;
			u32 r = 0, e = 0;
			if (!aff)
			{
				//|q| 's leading one , 21 bits from there , ones' complement . 0 : as 1
				u64 n = (u64)(d < 0 ? ~d : d);
				n = n ? n : 1;
				e = 64 - (u32)__builtin_clzll(n);
				r = mdl_rcp21((u32)(n << (64 - e) >> 43));
			}
			for (u32 j = 0; j < 2; j++)
			{
				u32 k = p->tk[j] >> (t * 4) & 15;
				s64 s = (s64)(b[j] + a->t[t][j].o[i]);
				if (aff)
					s = gx_tc_aff(s, k);
				else
				{
					s >>= 14;
					u64 n = (u64)(s < 0 ? ~s : s);
					mdl_ms.sb[!(mask >> i & 1)][n ? 65 - (u32)__builtin_clzll(n) : 1]++;
					s = mul_sr(s, r);
					s = d < 0 ? ~s : s;
					s32 sh = (s32)(k + e) - 30;
					s = gx_tc_wrap(sh >= 0 ? (u64)(s >> sh) : (u64)s << -sh);
				}
				q->tc[t][i][j] = (s32)s;
			}
		}
	}
}
