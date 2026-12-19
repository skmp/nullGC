//tev : indirect offsets , the 16 stages , z texture , alpha test of one quad . the rules are tev.cpp's (gc/gx/tev) , the
//data path has the fewest bits that keep them (COMMANDS.md 6.9) and one product a lerp . every stage w/ a texture
//samples , the texture unit needs the requests
#include "mdl.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/setup/fog.h"

void mdl_tev_setup(mdl_tev* t, const gx_snap* st)
{
	const u32* bp = st->bp;
	t->n = (bp[BP_GENMODE] >> 10 & 15) + 1;
	t->nind = bp[BP_GENMODE] >> 16 & 7;
	t->nind = t->nind > 4 ? 4 : t->nind;
	for (u32 i = 0; i < 16; i++)
	{
		mdl_tevst* s = &t->s[i];
		u32 k = bp[BP_TEV_KSEL + i / 2] >> ((i & 1) * 10), o = bp[BP_TEV_ORDER + i / 2] >> ((i & 1) * 12);
		s->cc = bp[BP_TEV_COLOR + i * 2];
		s->ac = bp[BP_TEV_ALPHA + i * 2];
		s->ic = bp[BP_IND_CMD + i];
		s->kc = k >> 4 & 31;
		s->ka = k >> 9 & 31;
		s->map = o & 7;
		s->coord = o >> 3 & 7;
		s->tex = o >> 6 & 1;
		s->chan = o >> 7 & 7;
		//codes 2-4 : channel 0
		if (s->chan >= 2 && s->chan <= 4)
			s->chan = 0;
	}
	for (u32 r = 0; r < 4; r++)
	{
		const u32 *g = &st->tevreg[0][r * 2], *k = &st->tevreg[1][r * 2];
		const u32 gv[4] = { g[0], g[1] >> 12, g[1], g[0] >> 12 }, kv[4] = { k[0], k[1] >> 12, k[1], k[0] >> 12 };
		for (u32 c = 0; c < 4; c++)
		{
			t->reg[r][c] = (s16)cuts((s32)gv[c], 11);
			t->konst[r][c] = (u8)kv[c];
		}
		u32 sw = (bp[BP_TEV_KSEL + r * 2] & 15) | (bp[BP_TEV_KSEL + r * 2 + 1] & 15) << 4;
		for (u32 c = 0; c < 4; c++)
			t->swap[r][c] = sw >> (c * 2) & 3;
		u32 ref = bp[BP_IND_REF] >> (r * 6), sc = bp[BP_IND_SCALE0 + r / 2] >> ((r & 1) * 8);
		t->imap[r] = ref & 7;
		t->icoord[r] = ref >> 3 & 7;
		t->iss[r] = sc & 15;
		t->its[r] = sc >> 4 & 15;
	}
	for (u32 m = 0; m < 3; m++)
	{
		const u32* v = &bp[BP_IND_MTX + m * 3];
		for (u32 c = 0; c < 3; c++)
		{
			t->im[m][0][c] = cuts((s32)v[c], 11);
			t->im[m][1][c] = cuts((s32)(v[c] >> 11), 11);
		}
		//5 of the 6 bits
		t->ie[m] = (v[0] >> 22 & 3) | (v[1] >> 22 & 3) << 2 | (v[2] >> 22 & 1) << 4;
	}
	t->at = bp[BP_ALPHA_TEST];
	t->zbias = bp[BP_ZTEX0] & 0xFFFFFF;
	t->zfmt = bp[BP_ZTEX1] & 3;
	t->zop = bp[BP_ZTEX1] >> 2 & 3;
	//op 3 : add
	if (t->zop == 3)
		t->zop = 1;
}

//v 2^(e - 20) , floor , the low 25 bits are used
static INLINE u32 iscale(s32 v, u32 e)
{
	return e >= 20 ? (u32)v << (e - 20) : (u32)(v >> (20 - e));
}

//a stage's coordinate and bump alpha of one pixel . it : the indirect texel , prev : the last stage's , 25 bits
static void ind_px(const mdl_tev* t, const mdl_tevst* s, const u8 it[4], const s32 tc[2], s32 prev[2], u32* bump)
{
	static const u8 osh[4] = { 0, 3, 4, 5 }, bsh[4] = { 0, 5, 4, 3 };
	u32 ic = s->ic, fmt = ic >> 2 & 3, bs = ic >> 7 & 3, mid = ic >> 9 & 3, kind = ic >> 11 & 3;
	const u32 raw[3] = { it[3], it[2], it[1] };
	*bump = bs ? cutu(raw[bs - 1] << bsh[fmt], 8) & (fmt ? 0xFF : 0xF8) : 0;
	//9 bits signed
	s32 o[3];
	for (u32 j = 0; j < 3; j++)
		o[j] = cuts((s32)(raw[j] >> osh[fmt]) + (!(ic >> (4 + j) & 1) ? 0 : fmt ? 1
		                                                                        : -128),
		            9);
	for (u32 r = 0; r < 2; r++)
	{
		u32 d = 0;
		if (mid && kind == 0)
		{
			const s32* m = t->im[mid - 1][r];
			s32 v = 0;
			for (u32 j = 0; j < 3; j++)
				v += (s32)mul(MU_IND, m[j], 11, o[j], 9);
			d = iscale(cuts(v, 21), t->ie[mid - 1]);
		}
		else if (mid && kind < 3)
			d = iscale(cuts((s32)mul(MU_IND, cuts(tc[r] >> 5, 11), 11, o[kind - 1], 9), 19), t->ie[mid - 1]);
		//wrap : 1-5 256 .. 16 texels , 6 7 nothing is left
		u32 w = ic >> (13 + r * 3) & 7, b = (u32)tc[r];
		b = !w ? b : w > 5 ? 0
		                   : cutu(b, GX_TC_FRAC + 9 - w);
		prev[r] = cuts((s32)(b + d + (ic >> 20 & 1 ? (u32)prev[r] : 0)), 25);
	}
}

static INLINE u32 konst(const mdl_tev* t, u32 sel, u32 c)
{
	//k / 8 , cut : 255 223 191 159 128 96 64 32
	if (sel < 8)
		return sel < 4 ? 255 - sel * 32 : 256 - sel * 32;
	if (sel < 16)
		return sel < 12 || c == 3 ? 0 : t->konst[sel - 12][c];
	return t->konst[sel & 3][sel >> 2 & 3];
}

static INLINE s32 sat(s32 v, u32 clamp)
{
	return clamp ? mdl_clampi(v, 0, 255) : mdl_clampi(v, -1024, 1023);
}

//one component . op : bias 0-1 , sub 2 , clamp 3 , scale 4-5 (BP_TEV_COLOR >> 16) , hit : the compare's
static s32 comb(u32 a, u32 b, u32 c, s32 d, u32 op, bool hit)
{
	u32 bias = op & 3, sub = op >> 2 & 1, cl = op >> 3 & 1, sc = op >> 4 & 3;
	if (bias == 3)
		return sat(cuts(d + (s32)(hit ? c : 0), 12), cl);
	//a (256 - c) + b c , c 0-256 : 16 bits , one 9x8
	s32 ba = (s32)(b - a);
	s32 l = (s32)cutu((a << 8) + (u32)mul(MU_TEV, ba, 9, c, -8) + (u32)(c >> 7 ? ba : 0), 16);
	d = cuts(d + (bias == 1 ? 128 : bias == 2 ? -128
	                                          : 0),
	         12);
	if (sc == 3)
		return sat(cuts(sub ? d - (l >> 8) : d + (l >> 8), 12) >> 1, cl);
	//the round is after the scale and the sign
	return sat(cuts(d * (1 << sc) + (((sub ? -(l << sc) : l << sc) + 128) >> 8), 14), cl);
}

//24 bit comparator
static INLINE bool cmp(u32 op, u32 a, u32 b)
{
	return op & 1 ? a == b : a > b;
}

static INLINE bool atest(u32 op, u32 a, u32 ref)
{
	return (op & 1 && a < ref) || (op & 2 && a == ref) || (op & 4 && a > ref);
}

//the combiner of one pixel
static void stage_px(const mdl_tev* t, const mdl_tevst* s, s16 r[4][4], const u8 tex[4], const u8 ras[4])
{
	u32 cc = s->cc, ac = s->ac;
	s32 ci[4][3], ai[4];
	for (u32 k = 0; k < 4; k++)
	{
		u32 q = cc >> (12 - k * 4) & 15;
		for (u32 c = 0; c < 3; c++)
			switch (q)
			{
			case 8:
			case 9:
				ci[k][c] = tex[q & 1 ? 3 : c];
				break;
			case 10:
			case 11:
				ci[k][c] = ras[q & 1 ? 3 : c];
				break;
			case 12:
				ci[k][c] = 255;
				break;
			case 13:
				ci[k][c] = 128;
				break;
			case 14:
				ci[k][c] = (s32)konst(t, s->kc, c);
				break;
			case 15:
				ci[k][c] = 0;
				break;
			default:
				ci[k][c] = r[q >> 1][q & 1 ? 3 : c];
				break;
			}
		q = ac >> (13 - k * 3) & 7;
		ai[k] = q < 4 ? r[q][3] : q == 4     ? tex[3]
		                          : q == 5   ? ras[3]
		                            : q == 6 ? (s32)konst(t, s->ka, 3)
		                                     : 0;
	}
	//a b c : 8 bits
	u32 a[4], b[4], c8[4];
	s32 o[4];
	for (u32 c = 0; c < 4; c++)
	{
		a[c] = (u8)(c < 3 ? ci[0][c] : ai[0]);
		b[c] = (u8)(c < 3 ? ci[1][c] : ai[1]);
		c8[c] = (u8)(c < 3 ? ci[2][c] : ai[2]);
	}
	for (u32 c = 0; c < 4; c++)
	{
		u32 op = (c < 3 ? cc : ac) >> 16 & 63, cop = op >> 2 & 1;
		u32 w = op >> 4;//compare : r , g r , b g r , the component
		bool hit;
		if (w == 3)
			hit = cmp(cop, a[c], b[c]);
		else
		{
			u32 m = (1u << (w * 8 + 8)) - 1;
			hit = cmp(cop, (a[0] | a[1] << 8 | a[2] << 16) & m, (b[0] | b[1] << 8 | b[2] << 16) & m);
		}
		o[c] = comb(a[c], b[c], c8[c], c < 3 ? ci[3][c] : ai[3], op, hit);
	}
	for (u32 c = 0; c < 4; c++)
		r[(c < 3 ? cc : ac) >> 22 & 3][c] = (s16)o[c];
}

void mdl_tev_shade(const mdl_tev* t, mdl* m, mdl_smp* smp, const gx_quad* in, gx_quad_out* out)
{
	u32 mask = in->mask;
	out->mask = 0;
	memcpy(out->z, in->z, sizeof(out->z));
	out->zf = gx_fog_z(in->zf, mask & 15);
	if (!mask)
		return;
	u8 it[4][4][4] = {};
	for (u32 k = 0; k < t->nind; k++)
	{
		s32 st[4][2];
		for (u32 p = 0; p < 4; p++)
		{
			st[p][0] = in->tc[t->icoord[k]][p][0] >> t->iss[k];
			st[p][1] = in->tc[t->icoord[k]][p][1] >> t->its[k];
		}
		smp(m, t->imap[k], st, 15, it[k]);
	}
	static const u8 no_it[4] = {};
	s16 reg[4][4][4];
	for (u32 p = 0; p < 4; p++)
		memcpy(reg[p], t->reg, sizeof(t->reg));
	s32 st[4][2] = {};
	for (u32 si = 0; si < t->n; si++)
	{
		const mdl_tevst* s = &t->s[si];
		u32 bt = s->ic & 3, bump[4];
		for (u32 p = 0; p < 4; p++)
			ind_px(t, s, bt < t->nind ? it[bt][p] : no_it, in->tc[s->coord][p], st[p], &bump[p]);
		u8 raw[4][4] = {};
		if (s->tex)
			smp(m, s->map, st, mask, raw);
		if (si == t->n - 1 && (t->zop == 1 || t->zop == 2))
		{
			//24 bit adders , they wrap
			u32 zmin = 0xFFFFFF;
			for (u32 p = 0; p < 4; p++)
			{
				const u8* r = raw[p];
				u32 zt = t->zfmt == 0 ? r[3] : t->zfmt == 1 ? (u32)(r[3] << 8 | r[0])
				                                            : (u32)(r[0] << 16 | r[1] << 8 | r[2]);
				u32 zf = cutu(zt + t->zbias + (t->zop == 1 ? in->zf[GX_FZ_FLOOR] : 0), 24);
				if (mask >> p & 1 && zf < zmin)
					zmin = zf;
				out->z[p] = cutu(zt + t->zbias + (t->zop == 1 ? in->z[p] : 0), 24);
			}
			out->zf = zmin;
		}
		const u8 *tsw = t->swap[s->ac >> 2 & 3], *rsw = t->swap[s->ac & 3];
		for (u32 p = 0; p < 4; p++)
		{
			u8 tex[4], ras[4];
			u32 ba = s->chan == 5 ? bump[p] : s->chan == 6 ? bump[p] | bump[p] >> 5
			                                               : 0;
			for (u32 c = 0; c < 4; c++)
			{
				tex[c] = raw[p][tsw[c]];
				ras[c] = (u8)(s->chan < 2 ? in->clr[s->chan][p][rsw[c]] : ba);
			}
			stage_px(t, s, reg[p], tex, ras);
		}
	}
	//the last stage's dests , the low 8 bits
	const mdl_tevst* l = &t->s[t->n - 1];
	for (u32 p = 0; p < 4; p++)
	{
		for (u32 c = 0; c < 4; c++)
			out->c[p][c] = (u8)reg[p][(c < 3 ? l->cc : l->ac) >> 22 & 3][c];
		u32 a = out->c[p][3], lg = t->at >> 22 & 3;
		bool t0 = atest(t->at >> 16 & 7, a, t->at & 255), t1 = atest(t->at >> 19 & 7, a, t->at >> 8 & 255);
		bool ok = lg == 0 ? t0 && t1 : lg == 1   ? t0 || t1
		                               : lg == 2 ? t0 != t1
		                                         : t0 == t1;
		out->mask |= (u32)(ok && (mask >> p & 1)) << p;
	}
}
