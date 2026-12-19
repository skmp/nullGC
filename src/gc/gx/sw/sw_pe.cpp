//pixel engine : z test (early/late) , shading (tev) , fog , blend/logic , dst alpha , dither ,
//update masks , efb formats
//
//BP_ZMODE : bit 0 enable , 1-3 func (never less equal lequal greater nequal gequal always) , 4 update
//BP_BLEND : 0 blend , 1 logic op , 2 dither , 3 color update , 4 alpha update , 5-7 dst factor ,
//  8-10 src factor , 12-15 logic op . blend wins over logic . bit 11 (subtract in the docs) does nothing on a wii ,
//  w/ or w/o blending (measured)
//BP_CONST_ALPHA : 0-7 alpha , 8 enable (dst alpha : the alpha written to the efb)
//BP_PE_CTRL : 0-2 pixel format , 3-5 z format , 6 z compare before texturing (early z)
//BP_FIELD_MASK : bit 0 even lines , bit 1 odd lines are written (efb y counted from 0 , even = 0 2 4 ..) . it only
//masks the writes : the fog's pixels (and the z texture's smallest) are the covered ones that passed early z on any line
//(measured) . early z on the masked lines : tested , not updated (*)
//
//z : early (BP_PE_CTRL bit 6) tests + updates w/ the rasterized z before the tev , so a pixel the alpha
//test kills later still wrote z (the documented hw behaviour) ; late tests + updates after the tev / alpha
//test w/ the tev's z (z texturing) . z off : no test , no write . the z format (BP_PE_CTRL bits 3-5) does nothing
//in formats 0 1 (all 24 bits , measured)
//rgb565_z16 (format 2 , gx_efb.h , measured) : 640 x 264 pixels of 3 samples , lines 264 and up are not drawn (*) ;
//every sample z tests (gx_zcomp of the z , against its own 16 bits) , blends and is written on its own , w/o
//multisampling all 3 get the same input . 565 by truncation , read back by bit replication . multisampling
//(BP_GENMODE bit 9) : the samples sw_raster.cpp found covered , the pixel's color and z (*) for each
//blend : factors 0-255 taken as 0-256 (f + (f >> 7)) , (s * sf + d * df) >> 8 , one sum , cut , clamped ;
//logic ops on all 4 channels . formats w/o alpha read dst alpha as 255
//dither (BP_BLEND bit 2 , rgba6/rgb565 only) : v + d - (v >> (8-k)) before dropping k bits , so 0 and 255 stay
//put . 6 bit channels : d = 0 2 / 3 1 by (x & 1 , y & 1) ; rgb565 red , blue (5 bits) : 2 that + ((x >> 1 ^ y >> 1) & 1) ,
//a 4x4 matrix 0 4 1 5 / 6 2 7 3 / 1 5 0 4 / 7 3 6 2 . alpha is not dithered
//fog (BP 0xEE-0xF2 , 0xE8-0xED) : one factor a quad , from the z of its pixels that got to the tev (setup/fog.h) ,
//rgb : (c (256 - f) + fog f + 128) >> 8
//bounding box (gx_bbox.h) : BP_PE_CTRL bit 6 set counts the covered pixels , clear the ones passing the alpha test and
//the z test on any line : the tev runs for every covered quad then (not only the ones w/ a pixel on a field line)
//and late z tests the pixels on masked lines w/o updating them
#include "sw_int.h"
#include "gc/gx/gx_cp.h"

sw_ds sw_ds0;
sw_shade_fn* sw_shade_hook;
u32 sw_bb[4];
thread_local gx_bb_acc sw_bb_acc = { GX_BB_EMPTY, -1, GX_BB_EMPTY, -1 };

void sw_bb_flush()
{
	gx_bbox_merge(sw_bb, &sw_bb_acc);
	sw_bb_acc.clear();
}

void sw_efb_dec(u32 fmt, u32 v, u8 c[4])
{
	sw_efb_dec_i(fmt, v, c);
}

u32 sw_efb_enc(u32 fmt, const u8 c[4])
{
	switch (fmt)
	{
	case SW_PF_RGBA6:
		return (u32)(c[0] >> 2) << 18 | (u32)(c[1] >> 2) << 12 | (u32)(c[2] >> 2) << 6 | (u32)(c[3] >> 2);
	case SW_PF_RGB565:
		return (u32)(c[0] >> 3) << 11 | (u32)(c[1] >> 2) << 5 | (u32)(c[2] >> 3);
	default:
		return (u32)c[0] << 16 | (u32)c[1] << 8 | c[2];
	}
}

void sw_pe_setup(const gx_snap* st)
{
	const u32* bp = st->bp;
	sw_pe_t& p = sw_ds0.pe;
	p.fmt = bp[BP_PE_CTRL] & 7;
	p.z16 = p.fmt == SW_PF_RGB565;
	p.zf = (bp[BP_PE_CTRL] >> 3) & 7;
	p.aa = p.z16 && ((bp[BP_GENMODE] >> 9) & 1);
	//byte k of BP 1 + (x & 1) + 2 (y & 1) : bits 0-3 x , 4-7 y , v for an odd coordinate , 12 - v for an even one
	for (u32 r = 0; r < 4; r++)
		for (u32 k = 0; k < 3; k++)
		{
			u32 b = (bp[BP_AA_PATTERN + r] >> (8 * k)) & 0xFF;
			p.aa_pos[r][k][0] = (s8)(r & 1 ? b & 15 : 12 - (b & 15));
			p.aa_pos[r][k][1] = (s8)(r & 2 ? b >> 4 : 12 - (b >> 4));
		}
	p.early = (bp[BP_PE_CTRL] >> 6) & 1;
	u32 zm = bp[BP_ZMODE];
	p.zen = zm & 1;
	p.zfunc = (zm >> 1) & 7;
	p.zupd = (zm >> 4) & 1;
	u32 bm = bp[BP_BLEND];
	p.blend = bm & 1;
	p.logic = (bm >> 1) & 1;
	p.dither = ((bm >> 2) & 1) && (p.fmt == SW_PF_RGBA6 || p.fmt == SW_PF_RGB565);
	p.df = (bm >> 5) & 7;
	p.sf = (bm >> 8) & 7;
	p.lop = (bm >> 12) & 15;
	u32 cm = p.fmt == SW_PF_RGBA6 ? 0xFFFFC0 : p.fmt == SW_PF_RGB565 ? 0xFFFF
	                                                                 : 0xFFFFFF;
	u32 am = p.fmt == SW_PF_RGBA6 ? 0x3F : 0;
	p.wmask = (((bm >> 3) & 1) ? cm : 0) | (((bm >> 4) & 1) ? am : 0);
	p.dsta = (bp[BP_CONST_ALPHA] >> 8) & 1;
	p.dsta_v = (u8)bp[BP_CONST_ALPHA];
	p.lines = bp[BP_FIELD_MASK] & 3;
	p.bb_cov = (bp[BP_PE_CTRL] >> 6) & 1;
	p.tlines = p.bb_cov ? p.lines : 3;
	gx_fog_setup(&p.fog, st);
	p.plain = !p.fog.type && !p.blend && !p.logic && !p.dither;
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

//z test for the pixels in mask , update for those in wr too , returns the passing ones
static u32 zquad(const sw_pe_t& p, const gx_quad* q, const u32* z, u32 mask, u32 wr = 15)
{
	u32 out = 0;
	for (u32 i = 0; i < 4; i++)
	{
		if (!(mask >> i & 1))
			continue;
		u32 idx = (u32)(q->y + GX_QUAD_PY(i)) * SW_EFB_W + (u32)(q->x + GX_QUAD_PX(i));
		if (!ztest(p.zfunc, z[i], SW_EFB_Z[idx]))
			continue;
		if (p.zupd && wr >> i & 1)
			SW_EFB_Z[idx] = z[i];
		out |= 1u << i;
	}
	return out;
}

//rgb565_z16 : the same per sample , sm / the result bit 3 i + k
static u32 zquad_f2(const sw_pe_t& p, const gx_quad* q, const u32* z, u32 sm, u32 wr)
{
	u32 out = 0;
	for (u32 i = 0; i < 4; i++)
	{
		u32 m = (sm >> (3 * i)) & 7;
		if (!m)
			continue;
		u32* w = SW_EFB_Z + gx_f2_idx((u32)(q->x + GX_QUAD_PX(i)), (u32)(q->y + GX_QUAD_PY(i)));
		u32 s[3], u = gx_zcomp(p.zf, z[i]), n = 0;
		gx_f2_get(w, s);
		for (u32 k = 0; k < 3; k++)
		{
			if (!(m >> k & 1) || !ztest(p.zfunc, u, s[k]))
				continue;
			if (p.zupd && wr >> i & 1)
				s[k] = u;
			n |= 1u << k;
		}
		if (p.zupd && wr >> i & 1)
			gx_f2_set(w, s);
		out |= n << (3 * i);
	}
	return out;
}

//the pixels of a sample mask
static INLINE u32 sm_px(u32 sm)
{
	u32 m = 0;
	for (u32 i = 0; i < 4; i++)
		m |= (u32)(((sm >> (3 * i)) & 7) != 0) << i;
	return m;
}
static INLINE u32 px_sm(u32 m)
{
	return (m & 1) * 7 | (m & 2) * 28 | (m & 4) * 112 | (m & 8) * 448;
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

//color of the pixel w/o fog , blending , logic op , dither (sw_pe_t plain)
static INLINE u32 plain_enc(const sw_pe_t& p, const u8* in)
{
	u8 s[4] = { in[0], in[1], in[2], p.dsta ? p.dsta_v : in[3] };
	return sw_efb_enc(p.fmt, s);
}

//the color word of pixel (x , y) over its old value e : s the tev color after the fog
static u32 pixel_c(const sw_pe_t& p, u32 x, u32 y, const u8* s, u32 e)
{
	u8 d[4], o[4];
	sw_efb_dec_i(p.fmt, e, d);
	if (p.blend)
	{
		for (u32 c = 0; c < 4; c++)
		{
			u32 v = (s[c] * bfac(p.sf, s, d, c, true) + d[c] * bfac(p.df, s, d, c, false)) >> 8;
			o[c] = (u8)(v > 255 ? 255 : v);
		}
	}
	else if (p.logic)
	{
		for (u32 c = 0; c < 4; c++)
			o[c] = (u8)logic(p.lop, s[c], d[c]);
	}
	else
		memcpy(o, s, 4);
	if (p.dsta)
		o[3] = p.dsta_v;
	if (p.dither)
	{
		static const u8 bayer[4] = { 0, 2, 3, 1 };
		u32 dv = bayer[(y & 1) * 2 + (x & 1)];
		for (u32 c = 0; c < 3; c++)
		{
			u32 k = p.fmt == SW_PF_RGBA6 || c == 1 ? 2 : 3;
			u32 t = k == 2 ? dv : 2 * dv + (((x >> 1) ^ (y >> 1)) & 1);
			o[c] = (u8)(o[c] + t - (o[c] >> (8 - k)));
		}
	}
	u32 nv = sw_efb_enc(p.fmt, o);
	return (e & ~p.wmask) | (nv & p.wmask);
}

//f : the fog factor , sm : rgb565_z16 , the samples written
static void pixel(const sw_ds* ds, u32 x, u32 y, const u8* in, u32 f, u32 sm = 7)
{
	const sw_pe_t& p = ds->pe;
	if (p.plain && ds->fast)
	{
		//the steps below w/ every one but dst alpha off
		u32* e = sw_efb + y * SW_EFB_W + x;
		*e = (*e & ~p.wmask) | (plain_enc(p, in) & p.wmask);
		return;
	}
	u8 s[4] = { in[0], in[1], in[2], in[3] };
	if (p.fog.type)
		for (u32 c = 0; c < 3; c++)
			s[c] = (u8)((s[c] * (256 - f) + p.fog.clr[c] * f + 128) >> 8);
	if (p.z16)
	{
		u32* w = sw_efb + gx_f2_idx(x, y);
		u32 v[3];
		gx_f2_get(w, v);
		for (u32 k = 0; k < 3; k++)
			if (sm >> k & 1)
				v[k] = pixel_c(p, x, y, s, v[k]);
		gx_f2_set(w, v);
		return;
	}
	u32* e = sw_efb + y * SW_EFB_W + x;
	*e = pixel_c(p, x, y, s, *e);
}

//rgb565_z16 : pe_quad per sample (sm : q->sm w/ multisampling , else all 3 of a covered pixel)
static void pe_quad_f2(const sw_ds* s, gx_quad* q, u32* tm)
{
	const sw_pe_t& p = s->pe;
	if (tm)
		tm[0] = tm[1] = tm[2] = tm[3] = 0;
	u32 fl = SW_FIELD_PX(p.lines), sm = p.aa ? q->sm & px_sm(q->mask) : px_sm(q->mask);
	if (q->y >= GX_F2_H)
		sm = 0;
	u32 m = sm_px(sm);
	if (tm)
		tm[0] = m & fl;
	if (p.bb_cov && m)
		sw_bb_quad(q);
	if (!(m & SW_FIELD_PX(p.tlines)))
		return;
	if (p.early && p.zen)
	{
		sm = zquad_f2(p, q, q->z, sm, fl);
		m = sm_px(sm);
		if (!(m & fl))
			return;
	}
	if (tm)
		tm[1] = m & fl;
	q->mask = m;
	gx_quad_out o;
	if (sw_shade_hook)
		sw_shade_hook(q, &o);
	else
		tev_shade(s->tev, s->tex, q, &o);
	m &= o.mask;
	sm &= px_sm(m);
	if (tm)
		tm[2] = m & fl;
	if (!p.early && p.zen)
		sm = zquad_f2(p, q, o.z, sm, fl);
	m = sm_px(sm);
	if (m && !p.bb_cov)
		sw_bb_quad(q);
	m &= fl;
	sm &= px_sm(m);
	if (tm)
		tm[3] = m;
	if (!m)
		return;
	u32 f = p.fog.type ? gx_fog_factor(&p.fog, q->x, s->ofs_x, o.zf) : 0;
	for (u32 i = 0; i < 4; i++)
		if (m >> i & 1)
			pixel(s, (u32)(q->x + GX_QUAD_PX(i)), (u32)(q->y + GX_QUAD_PY(i)), o.c[i], f, (sm >> (3 * i)) & 7);
}

//tm : the trace's masks (sw_pe_quad_t) , 0 (folded away) in sw_pe_quad
static INLINE void pe_quad(const sw_ds* s, gx_quad* q, u32* tm)
{
	const sw_pe_t& p = s->pe;
	if (p.z16)
	{
		pe_quad_f2(s, q, tm);
		return;
	}
	if (tm)
		tm[0] = tm[1] = tm[2] = tm[3] = 0;
	u32 fl = SW_FIELD_PX(p.lines), m = q->mask;
	if (tm)
		tm[0] = m & fl;
	if (p.bb_cov)
		sw_bb_quad(q);
	if (!(m & SW_FIELD_PX(p.tlines)))
		return;
	if (p.early && p.zen)
	{
		m = zquad(p, q, q->z, m, fl);
		if (!(m & fl))
			return;
	}
	if (tm)
		tm[1] = m & fl;
	//the tev sees the fog's pixels
	q->mask = m;
	gx_quad_out o;
	if (sw_shade_hook)
		sw_shade_hook(q, &o);
	else
		tev_shade(s->tev, s->tex, q, &o);
	m &= o.mask;
	if (tm)
		tm[2] = m & fl;
	if (!p.early && p.zen)
		m = zquad(p, q, o.z, m, fl);
	if (m && !p.bb_cov)
		sw_bb_quad(q);
	m &= fl;
	if (tm)
		tm[3] = m;
	if (!m)
		return;
	u32 f = p.fog.type ? gx_fog_factor(&p.fog, q->x, s->ofs_x, o.zf) : 0;
	for (u32 i = 0; i < 4; i++)
		if (m >> i & 1)
			pixel(s, (u32)(q->x + GX_QUAD_PX(i)), (u32)(q->y + GX_QUAD_PY(i)), o.c[i], f);
}

void sw_pe_quad(gx_quad* q)
{
	sw_ds0.tev = sw_tev;
	sw_ds0.tex = sw_tex;
	pe_quad(&sw_ds0, q, 0);
}

void sw_pe_quad_s(const sw_ds* s, gx_quad* q)
{
	pe_quad(s, q, 0);
}

void sw_pe_quad_t(gx_quad* q, u32 m[4])
{
	sw_ds0.tev = sw_tev;
	sw_ds0.tex = sw_tex;
	pe_quad(&sw_ds0, q, m);
}

//constant tev output (sw_cst)
//exact : tev_shade's pixels are independent but for the texture lod (all 4 coords) , each one's output is a
//function of its ras colors , its texels , its z (z texture add only) and the regs . k's prims have the same ras
//colors at every pixel (setup/ : sum bn_k C / D = C , D = sum bn_k) , tev_flat makes every sample the same
//texel for any coords (or 0) and rules out z add , so the quad of k's colors gives every pixel's color , alpha
//test and z (replace) . the pixels outside a quad's mask are never written , the tev's values for them don't
//matter
void sw_cst_tev(const sw_ds* s, sw_cst* k)
{
	if (k->ok)
	{
		if (k->n < 2)
		{
			tev_touch(s->tev, s->tex);
			k->n++;
		}
		return;
	}
	gx_quad q;
	memset(&q, 0, sizeof(q));
	q.mask = 15;
	for (u32 c = 0; c < 2; c++)
		for (u32 i = 0; i < 4; i++)
			memcpy(q.clr[c][i], k->clr[c], sizeof(k->clr[c]));
	gx_quad_out o;
	tev_shade(s->tev, s->tex, &q, &o);
	memcpy(k->c, o.c[0], 4);
	k->pass = o.mask & 1;
	k->z = o.z[0];
	k->zf = o.zf;
	k->v = plain_enc(s->pe, k->c);
	k->ok = true;
	k->n = 1;
}

void sw_pe_quad_c(const sw_ds* s, gx_quad* q, sw_cst* k)
{
	const sw_pe_t& p = s->pe;
	u32 fl = SW_FIELD_PX(p.lines), m = q->mask;
	if (p.bb_cov)
		sw_bb_quad(q);
	if (!(m & SW_FIELD_PX(p.tlines)))
		return;
	if (p.early && p.zen)
	{
		m = zquad(p, q, q->z, m, fl);
		if (!(m & fl))
			return;
	}
	sw_cst_tev(s, k);
	if (!k->pass)
		return;
	u32 zf = k->zrep ? k->zf : gx_fog_z(q->zf, m);
	if (!p.early && p.zen)
	{
		u32 z[4];
		for (u32 i = 0; i < 4; i++)
			z[i] = k->zrep ? k->z : q->z[i];
		m = zquad(p, q, z, m, fl);
	}
	if (m && !p.bb_cov)
		sw_bb_quad(q);
	m &= fl;
	if (!m)
		return;
	u32 f = p.fog.type ? gx_fog_factor(&p.fog, q->x, s->ofs_x, zf) : 0;
	for (u32 i = 0; i < 4; i++)
	{
		if (!(m >> i & 1))
			continue;
		u32 x = (u32)(q->x + GX_QUAD_PX(i)), y = (u32)(q->y + GX_QUAD_PY(i));
		if (p.plain)
		{
			u32* e = sw_efb + y * SW_EFB_W + x;
			*e = (*e & ~p.wmask) | (k->v & p.wmask);
		}
		else
			pixel(s, x, y, k->c, f);
	}
}

//the pixels of a line one by one , in any order (a pixel only reads / writes its own efb words) , the steps of
//sw_pe_quad_c . !wr (a masked line , tlines) : late z tests only , for the bounding box
void sw_pe_span_c(const sw_ds* s, s32 y, s32 xl, s32 xr, u32 z, u32 zf, const sw_cst* k, bool wr)
{
	const sw_pe_t& p = s->pe;
	bool ez = p.early && p.zen, lz = !p.early && p.zen;
	if (p.bb_cov)
		sw_bb_acc.add(xl, xr, y, y);
	if (!ez && !k->pass)
		return;
	u32 zze = z, zzl = k->zrep ? k->z : z;
	u32* e = sw_efb + y * SW_EFB_W;
	u32* zb = SW_EFB_Z + y * SW_EFB_W;
	u32 wm = p.wmask, v = k->v & wm;
	if (!lz && !p.bb_cov)
		sw_bb_acc.add(xl, xr, y, y);
	if (!wr)
	{
		//late z w/ pass (bb_cov : the field lines only)
		if (lz)
			for (s32 x = xl; x <= xr; x++)
				if (ztest(p.zfunc, zzl, zb[x]))
					sw_bb_acc.add(x, x, y, y);
		return;
	}
	if (!p.zen && p.plain)
	{
		for (s32 x = xl; x <= xr; x++)
			e[x] = (e[x] & ~wm) | v;
		return;
	}
	//the fog factor changes every quad , w/ range adjust only
	u32 f = 0;
	zf = k->zrep ? k->zf : zf;
	if (p.fog.type)
		f = gx_fog_factor(&p.fog, xl, s->ofs_x, zf);
	bool fr = p.fog.type && p.fog.range;
	//the late z passes (x goes up)
	s32 bl = -1, br = -1;
	for (s32 x = xl; x <= xr; x++)
	{
		if (fr && !(x & 1) && x != xl)
			f = gx_fog_factor(&p.fog, x, s->ofs_x, zf);
		if (ez)
		{
			if (!ztest(p.zfunc, zze, zb[x]))
				continue;
			if (p.zupd)
				zb[x] = zze;
			if (!k->pass)
				continue;
		}
		if (lz)
		{
			if (!ztest(p.zfunc, zzl, zb[x]))
				continue;
			if (p.zupd)
				zb[x] = zzl;
			bl = bl < 0 ? x : bl;
			br = x;
		}
		if (p.plain)
			e[x] = (e[x] & ~wm) | v;
		else
			pixel(s, (u32)x, (u32)y, k->c, f);
	}
	if (br >= 0 && !p.bb_cov)
		sw_bb_acc.add(bl, br, y, y);
}
