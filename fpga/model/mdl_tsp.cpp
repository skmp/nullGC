//tsp : a span -> its quads -> attributes of all 4 pixels (gx_px_*) -> tev (tev_shade , the reference combiner ,
//its texture samples go to the model's texture unit) -> pe : late z (PEZ prims) , fog , blend / subtract / logic ,
//dst alpha , dither , format encode , write mask merge into the tile buffer (sw_pe.cpp's pixel() , COMMANDS.md 6.6)
#include "mdl.h"

void mdl_efb_dec(u32 fmt, u32 v, u8 c[4])
{
	if (fmt == 1)
	{
		u32 r = (v >> 18) & 63, g = (v >> 12) & 63, b = (v >> 6) & 63, a = v & 63;
		c[0] = (u8)(r << 2 | r >> 4);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 2 | b >> 4);
		c[3] = (u8)(a << 2 | a >> 4);
	}
	else if (fmt == 2)
	{
		u32 r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		c[0] = (u8)(r << 3 | r >> 2);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 3 | b >> 2);
		c[3] = 255;
	}
	else
	{
		c[0] = (u8)(v >> 16);
		c[1] = (u8)(v >> 8);
		c[2] = (u8)v;
		c[3] = 255;
	}
}

u32 mdl_efb_enc(u32 fmt, const u8 c[4])
{
	if (fmt == 1)
		return (u32)(c[0] >> 2) << 18 | (u32)(c[1] >> 2) << 12 | (u32)(c[2] >> 2) << 6 | (u32)(c[3] >> 2);
	if (fmt == 2)
		return (u32)(c[0] >> 3) << 11 | (u32)(c[1] >> 2) << 5 | (u32)(c[2] >> 3);
	return (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
}

void mdl_pe_setup(mdl_state* s, const gx_snap* st)
{
	const u32* bp = st->bp;
	s->fmt = bp[BP_PE_CTRL] & 7;
	s->z16 = s->fmt == 2;
	u32 zm = bp[BP_ZMODE];
	s->zen = zm & 1;
	s->zfunc = (zm >> 1) & 7;
	s->zupd = (zm >> 4) & 1;
	u32 bm = bp[BP_BLEND];
	s->blend = bm & 1;
	s->logic = (bm >> 1) & 1;
	s->dither = ((bm >> 2) & 1) && (s->fmt == 1 || s->fmt == 2);
	s->df = (bm >> 5) & 7;
	s->sf = (bm >> 8) & 7;
	s->sub = (bm >> 11) & 1;
	s->lop = (bm >> 12) & 15;
	s->dsta = (bp[BP_CONST_ALPHA] >> 8) & 1;
	s->dsta_v = (u8)bp[BP_CONST_ALPHA];
	s->lines = bp[BP_FIELD_MASK] & 3;
	s->ofs_x = (s32)(bp[BP_SCISSOR_OFS] & 0x3FF) * 2;
	gx_fog_setup(&s->fog, st);
}

static INLINE bool ztest(u32 func, u32 z, u32 old)
{
	switch (func)
	{
	case 0:
		return false;
	case 1:
		return z < old;
	case 2:
		return z == old;
	case 3:
		return z <= old;
	case 4:
		return z > old;
	case 5:
		return z != old;
	case 6:
		return z >= old;
	default:
		return true;
	}
}

static INLINE u32 bfac(u32 f, const u8* s, const u8* d, u32 ch, bool src)
{
	u32 v;
	switch (f)
	{
	case 0:
		return 0;
	case 1:
		return 256;
	case 2:
		v = src ? d[ch] : s[ch];
		break;
	case 3:
		v = 255 - (src ? d[ch] : s[ch]);
		break;
	case 4:
		v = s[3];
		break;
	case 5:
		v = 255 - s[3];
		break;
	case 6:
		v = d[3];
		break;
	default:
		v = 255 - d[3];
		break;
	}
	return v + (v >> 7);
}

static INLINE u32 logic(u32 op, u32 s, u32 d)
{
	u32 r;
	switch (op)
	{
	case 0:
		r = 0;
		break;
	case 1:
		r = s & d;
		break;
	case 2:
		r = s & ~d;
		break;
	case 3:
		r = s;
		break;
	case 4:
		r = ~s & d;
		break;
	case 5:
		r = d;
		break;
	case 6:
		r = s ^ d;
		break;
	case 7:
		r = s | d;
		break;
	case 8:
		r = ~(s | d);
		break;
	case 9:
		r = ~(s ^ d);
		break;
	case 10:
		r = ~d;
		break;
	case 11:
		r = s | ~d;
		break;
	case 12:
		r = ~s;
		break;
	case 13:
		r = ~s | d;
		break;
	case 14:
		r = ~(s & d);
		break;
	default:
		r = 255;
		break;
	}
	return r & 255;
}

//pe : one pixel (x , y efb) into the tile buffer
void mdl_pe_px(mdl* m, const mdl_state* s, u32 x, u32 y, const u8* in, u32 z)
{
	u8 sc[4] = { in[0], in[1], in[2], in[3] };
	if (s->fog.type)
	{
		u32 f = gx_fog_factor(&s->fog, (s32)x, s->ofs_x, z);
		for (u32 c = 0; c < 3; c++)
			sc[c] = (u8)((sc[c] * (256 - f) + s->fog.clr[c] * f + 128) >> 8);
	}
	u32* e = &m->tb_c[(y & 31) * 32 + (x & 31)];
	u8 d[4], o[4];
	mdl_efb_dec(s->fmt, *e, d);
	if (s->blend && s->sub)
	{
		for (u32 c = 0; c < 4; c++)
			o[c] = (u8)(d[c] > sc[c] ? d[c] - sc[c] : 0);
	}
	else if (s->blend)
	{
		for (u32 c = 0; c < 4; c++)
		{
			u32 v = (sc[c] * bfac(s->sf, sc, d, c, true) + d[c] * bfac(s->df, sc, d, c, false) + 128) >> 8;
			o[c] = (u8)(v > 255 ? 255 : v);
		}
	}
	else if (s->logic)
	{
		for (u32 c = 0; c < 4; c++)
			o[c] = (u8)logic(s->lop, sc[c], d[c]);
	}
	else
		memcpy(o, sc, 4);
	if (s->dsta)
		o[3] = s->dsta_v;
	if (s->dither)
	{
		static const u8 bayer[4] = { 0, 2, 3, 1 };
		u32 dv = bayer[(y & 1) * 2 + (x & 1)];
		for (u32 c = 0; c < 3; c++)
		{
			u32 k = s->fmt == 1 || c == 1 ? 2 : 3;
			o[c] = (u8)(o[c] + (dv << (k - 2)) - (o[c] >> (8 - k)));
		}
	}
	u32 nv = mdl_efb_enc(s->fmt, o);
	*e = (*e & ~s->wmask) | (nv & s->wmask);
	m->tb_cw = true;
	m->perf[P_PX_WRITTEN]++;
}

//tev sampler : the model's texture unit , one request per call (in tev call order : indirect stages , then the
//stages w/ a texture , tev_fetch_plan)
static const mdl_state* cur_st;

static void sampler(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	mdl* m = (mdl*)(void*)t;
	mdl_req r;
	r.n = r.nmiss = 0;
	u32 k = (u32)m->qreq.size();
	r.ind = k < cur_st->nfetch && cur_st->plan[k].ind;
	r.dep = k < cur_st->nfetch && cur_st->plan[k].dep;
	m->cov[C_TEV_DEP] += r.dep;
	m->qreq.push_back(r);
	m->cur_req = &m->qreq.back();
	mdl_tex_sample(m, &cur_st->map[map & 7], st, mask, out);
	m->cur_req = 0;
}

void mdl_tsp_state(mdl_state* s)
{
	tev_set_sampler(s->tev, sampler);
	s->nfetch = tev_fetch_plan(s->tev, s->plan);
}

double mdl_tsp_span(mdl* m, const mdl_span* sp)
{
	const mdl_prim* pr = &m->prims[sp->prim];
	const gx_prim* p = &pr->p;
	const mdl_state* s = pr->s;
	cur_st = s;
	s32 X0 = (s32)(m->tile % MDL_TX) * MDL_TS, Y0 = (s32)(m->tile / MDL_TX) * MDL_TS;
	u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
	u32 bc = (s->nstages + m->c.tev_par - 1) / m->c.tev_par;
	double done = sp->t;
	m->perf[P_SPANS]++;
	for (u32 qx = 0; qx < 16; qx++)
	{
		u32 lo = (u32)(sp->mask >> (qx * 2)) & 3, hi = (u32)(sp->mask >> (32 + qx * 2)) & 3;
		u32 mask = lo | hi << 2;
		if (!mask)
			continue;
		m->perf[P_QUADS]++;
		u64* cv = m->cov;
		cv[C_PE_BLEND] += s->blend && !s->sub;
		cv[C_PE_SUB] += s->blend && s->sub;
		cv[C_PE_LOGIC] += !s->blend && s->logic && s->lop != 3;
		cv[C_PE_DITHER] += s->dither;
		cv[C_PE_DSTA] += s->dsta;
		cv[C_PE_FOG] += s->fog.type != 0;
		cv[C_PE_LATEZ] += sp->pez;
		cv[C_PE_FMT + (s->fmt < 4 ? s->fmt : 3)]++;
		cv[C_PE_WMASK] += s->wmask != gv_wmask(s->fmt, 0x18);
		cv[C_PE_Z16] += s->z16 && s->zen;
		cv[C_TEV_IND] += s->nind != 0;
		cv[C_TEV_ZTEX] += s->zop != 0;
		cv[C_TEV_AKILL] += !(s->isp & GV_ISP_ATRIV);
		cv[C_TEV_GT4] += s->nstages > 4;
		m->perf[P_SHADED_PX] += __builtin_popcount(mask);
		//attributes (quad_attr) , all 4 pixels
		gx_quad q;
		memset(&q, 0, sizeof(q));
		q.x = X0 + (s32)qx * 2;
		q.y = Y0 + (s32)sp->row * 2;
		q.mask = mask;
		for (u32 i = 0; i < 4; i++)
		{
			s32 e[3], bn[3];
			gx_px_edges(p, q.x + GX_QUAD_PX(i), q.y + GX_QUAD_PY(i), e);
			q.z[i] = gx_px_z(p, e);
			s32 d = gx_px_weights(p, e, bn);
			for (u32 c = 0; c < ncol; c++)
				for (u32 j = 0; j < 4; j++)
					q.clr[c][i][j] = gx_px_color(p->c[c][j], bn, d);
			for (u32 t = 0; t < ntex; t++)
			{
				if (p->flags & (GX_PF_TC0 << t))
					q.tc[t][i][0] = q.tc[t][i][1] = 0;
				else
					gx_px_tc(p->t[t], bn, p->tsh >> (t * 4) & 15, q.tc[t][i]);
			}
		}
		//tev + texture unit
		m->qreq.clear();
		gx_quad_out o;
		tev_shade(s->tev, (const tex_ctx*)(void*)m, &q, &o);
		u32 pm = mask & o.mask;
		if (m->hk)
			for (u32 i = 0; i < 4; i++)
				if (pm >> i & 1)
					m->hk->pe_px(m, s, (u32)(q.x + GX_QUAD_PX(i)), (u32)(q.y + GX_QUAD_PY(i)), o.c[i], o.z[i], sp->pez);
		//pe : late z on the alpha test survivors , then the writes , pixel order
		if (sp->pez)
		{
			u32 zm = 0;
			for (u32 i = 0; i < 4; i++)
			{
				if (!(pm >> i & 1))
					continue;
				u32 ti = (u32)(q.y - Y0 + GX_QUAD_PY(i)) * 32 + (u32)(q.x - X0 + GX_QUAD_PX(i));
				u32 zz = s->z16 ? o.z[i] & 0xFFFF00 : o.z[i];
				if (!ztest(s->zfunc, zz, m->tb_z[ti]))
					continue;
				if (s->zupd)
				{
					m->tb_z[ti] = zz;
					m->tb_zw = true;
				}
				zm |= 1u << i;
			}
			pm = zm;
		}
		for (u32 i = 0; i < 4; i++)
			if (pm >> i & 1)
				mdl_pe_px(m, s, (u32)(q.x + GX_QUAD_PX(i)), (u32)(q.y + GX_QUAD_PY(i)), o.c[i], o.z[i]);

		//timing : front end (attributes , addresses) 1 quad a clock , the texture queue , the tev back end
		double f = m->tsp_f + 1 > sp->t ? m->tsp_f + 1 : sp->t, fi;
		double rdy = mdl_tex_time(m, f, &fi);
		double b0 = m->tsp_b + bc, b1 = fi + m->c.tsp_pipe;
		double nb = b0 > b1 ? b0 : b1;
		double b = nb > rdy ? nb : rdy;
		if (b > nb)
		{
			m->perf[P_TEX_STALL_CLK] += (u64)(b - nb);
			m->perf[P_TSP_STALL] += (u64)(b - nb);
		}
		for (u32 k : m->rq_last)
			m->rq_c[k] = b;
		m->tsp_f = fi;
		m->tsp_b = b;
		double pe = m->pe_t + 1 > b ? m->pe_t + 1 : b;
		if (pe > b)
			m->perf[P_PE_STALL] += (u64)(pe - b);
		m->pe_t = pe;
		double ret = pe + m->c.pe_lat;
		if (sp->pez && ret > m->pez_t)
			m->pez_t = ret;
		if (ret > m->now)
			m->now = ret;
		done = b;
	}
	return done;
}
