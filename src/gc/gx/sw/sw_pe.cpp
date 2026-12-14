//pixel engine : z test (early/late) , shading (tev) , fog , blend/logic/subtract , dst alpha , dither ,
//update masks , efb formats
//
//BP_ZMODE : bit 0 enable , 1-3 func (never less equal lequal greater nequal gequal always) , 4 update
//BP_BLEND : 0 blend , 1 logic op , 2 dither , 3 color update , 4 alpha update , 5-7 dst factor ,
//  8-10 src factor , 11 subtract , 12-15 logic op . subtract wins over blend , blend over logic
//BP_CONST_ALPHA : 0-7 alpha , 8 enable (dst alpha : the alpha written to the efb)
//BP_PE_CTRL : 0-2 pixel format , 3-5 z format , 6 z compare before texturing (early z)
//BP_FIELD_MASK : bit 0 odd lines , bit 1 even lines are written (efb y counted from 0 , even = 0 2 4 ..)
//
//z : early (BP_PE_CTRL bit 6) tests + updates w/ the rasterized z before the tev , so a pixel the alpha
//test kills later still wrote z (the documented hw behaviour) ; late tests + updates after the tev / alpha
//test w/ the tev's z (z texturing) . z off : no test , no write . rgb565_z16 compares/stores the top 16 bits
//blend : factors 0-255 taken as 0-256 (f + (f >> 7)) , (s * sf + d * df + 128) >> 8 , clamped ;
//subtract : d - s clamped at 0 ; logic ops on all 4 channels . formats w/o alpha read dst alpha as 255
//dither (BP_BLEND bit 2 , rgba6/rgb565 only) : 2x2 ordered (bayer 0 2 / 3 1) , v + (d << (k-2)) - (v >> (8-k))
//before dropping k bits , so 0 and 255 stay put . alpha is not dithered
//fog (BP 0xEE-0xF2 , 0xE8-0xED) : ze = a / (b - zs) (perspective) or a * zs (ortho) w/ the regs' scaling ,
//range adjust ze *= k[|x - center| / 32] / 256 , f = ze - c , then by type : linear f , exp 1 - 2^-8f ,
//exp2 1 - 2^-8f^2 , backexp 2^-8(1-f) , backexp2 2^-8(1-f)^2 (f clamped 0-1 first) , applied to rgb as
//f * 256 rounded : (c (256 - f) + fog f + 128) >> 8
#include "sw_int.h"
#include "gc/gx/gx_cp.h"

sw_pe_t sw_pe;
sw_shade_fn* sw_shade_hook;

void sw_efb_dec(u32 fmt, u32 v, u8 c[4])
{
	switch (fmt)
	{
	case SW_PF_RGBA6: {
		u32 r = (v >> 18) & 63, g = (v >> 12) & 63, b = (v >> 6) & 63, a = v & 63;
		c[0] = (u8)(r << 2 | r >> 4);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 2 | b >> 4);
		c[3] = (u8)(a << 2 | a >> 4);
		break;
	}
	case SW_PF_RGB565: {
		u32 r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
		c[0] = (u8)(r << 3 | r >> 2);
		c[1] = (u8)(g << 2 | g >> 4);
		c[2] = (u8)(b << 3 | b >> 2);
		c[3] = 255;
		break;
	}
	default:
		c[0] = (u8)(v >> 16);
		c[1] = (u8)(v >> 8);
		c[2] = (u8)v;
		c[3] = 255;
		break;
	}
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

//fog a/c : sign bit 19 , 8 bit exponent 11-18 , 11 bit mantissa 0-10 (the top of an ieee single)
static f32 fog_f(u32 r)
{
	u32 b = (r & 0x7FFFF) << 12 | ((r >> 19) & 1) << 31;
	f32 f;
	memcpy(&f, &b, 4);
	return f;
}

void sw_pe_setup(const gx_snap* st)
{
	const u32* bp = st->bp;
	sw_pe_t& p = sw_pe;
	p.fmt = bp[BP_PE_CTRL] & 7;
	p.z16 = p.fmt == SW_PF_RGB565;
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
	p.sub = (bm >> 11) & 1;
	p.lop = (bm >> 12) & 15;
	u32 cm = p.fmt == SW_PF_RGBA6 ? 0xFFFFC0 : p.fmt == SW_PF_RGB565 ? 0xFFFF
	                                                                 : 0xFFFFFF;
	u32 am = p.fmt == SW_PF_RGBA6 ? 0x3F : 0;
	p.wmask = (((bm >> 3) & 1) ? cm : 0) | (((bm >> 4) & 1) ? am : 0);
	p.dsta = (bp[BP_CONST_ALPHA] >> 8) & 1;
	p.dsta_v = (u8)bp[BP_CONST_ALPHA];
	p.lines = bp[BP_FIELD_MASK] & 3;
	u32 f3 = bp[BP_FOG0 + 3];
	p.fog = (f3 >> 21) & 7;
	if (p.fog == 1 || p.fog == 3)
		p.fog = 0;
	p.fog_ortho = (f3 >> 20) & 1;
	p.fog_a = fog_f(bp[BP_FOG0]);
	p.fog_c = fog_f(f3);
	p.fog_bmag = (s32)(bp[BP_FOG0 + 1] & 0xFFFFFF);
	p.fog_bsh = bp[BP_FOG0 + 2] & 31;
	p.fog_range = (bp[BP_FOG_RANGE] >> 10) & 1;
	p.fog_center = (s32)(bp[BP_FOG_RANGE] & 0x3FF);
	for (u32 i = 0; i < 10; i++)
		p.fog_k[i] = (bp[BP_FOG_RANGE_K + i / 2] >> ((i & 1) * 12)) & 0xFFF;
	u32 fc = bp[BP_FOG_COLOR];
	p.fog_clr[0] = (fc >> 16) & 255;
	p.fog_clr[1] = (fc >> 8) & 255;
	p.fog_clr[2] = fc & 255;
}

//2^x for x <= 0 : 2^n (exact) * 2^r , r in [0 , 1) by a polynomial (taylor of e^(r ln2) , 10 terms ,
//error < 1e-9 , far below the 8 bit fog factor)
f64 sw_exp2(f64 x)
{
	if (x < -64)
		return 0;
	s32 n = (s32)x;
	if ((f64)n > x)
		n--;
	f64 r = (x - (f64)n) * 0.69314718055994531;
	f64 t = 1, s = 1;
	for (u32 i = 1; i <= 10; i++)
	{
		t = t * r / (f64)i;
		s = s + t;
	}
	f64 m = 1;
	for (s32 i = 0; i < -n; i++)
		m = m * 0.5;
	return s * m;
}

static u32 fog_factor(u32 x, u32 z)
{
	const sw_pe_t& p = sw_pe;
	f32 ze;
	if (p.fog_ortho)
	{
		ze = p.fog_a * (f32)(1u << p.fog_bsh) * ((f32)z / 16777216.0f);
	}
	else
	{
		s32 den = p.fog_bmag - (s32)(z >> p.fog_bsh);
		ze = den > 0 ? p.fog_a * 16777216.0f / (f32)den : 1e30f;
	}
	if (p.fog_range)
	{
		s32 d = (s32)x + sw_ofs_x - p.fog_center;
		d = d < 0 ? -d : d;
		u32 i = (u32)d >> 5;
		ze = ze * (f32)p.fog_k[i > 9 ? 9 : i] / 256.0f;
	}
	f64 f = (f64)(ze - p.fog_c);
	f = !(f > 0) ? 0 : f > 1 ? 1
	                         : f;
	switch (p.fog)
	{
	case 4:
		f = 1 - sw_exp2(-8 * f);
		break;
	case 5:
		f = 1 - sw_exp2(-8 * f * f);
		break;
	case 6:
		f = sw_exp2(-8 * (1 - f));
		break;
	case 7:
		f = sw_exp2(-8 * (1 - f) * (1 - f));
		break;
	}
	f = !(f > 0) ? 0 : f > 1 ? 1
	                         : f;
	return (u32)(f * 256 + 0.5);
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

//z test + update for the pixels in mask , returns the passing ones
static u32 zquad(const gx_quad* q, const u32* z, u32 mask)
{
	const sw_pe_t& p = sw_pe;
	u32 out = 0;
	for (u32 i = 0; i < 4; i++)
	{
		if (!(mask >> i & 1))
			continue;
		u32 idx = (u32)(q->y + GX_QUAD_PY(i)) * SW_EFB_W + (u32)(q->x + GX_QUAD_PX(i));
		u32 zz = p.z16 ? z[i] & 0xFFFF00 : z[i];
		if (!ztest(p.zfunc, zz, SW_EFB_Z[idx]))
			continue;
		if (p.zupd)
			SW_EFB_Z[idx] = zz;
		out |= 1u << i;
	}
	return out;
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

static void pixel(u32 x, u32 y, const u8* in, u32 z)
{
	const sw_pe_t& p = sw_pe;
	u8 s[4] = { in[0], in[1], in[2], in[3] };
	if (p.fog)
	{
		u32 f = fog_factor(x, z);
		for (u32 c = 0; c < 3; c++)
			s[c] = (u8)((s[c] * (256 - f) + p.fog_clr[c] * f + 128) >> 8);
	}
	u32* e = sw_efb + y * SW_EFB_W + x;
	u8 d[4], o[4];
	sw_efb_dec(p.fmt, *e, d);
	if (p.blend && p.sub)
	{
		for (u32 c = 0; c < 4; c++)
			o[c] = (u8)(d[c] > s[c] ? d[c] - s[c] : 0);
	}
	else if (p.blend)
	{
		for (u32 c = 0; c < 4; c++)
		{
			u32 v = (s[c] * bfac(p.sf, s, d, c, true) + d[c] * bfac(p.df, s, d, c, false) + 128) >> 8;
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
			o[c] = (u8)(o[c] + (dv << (k - 2)) - (o[c] >> (8 - k)));
		}
	}
	u32 nv = sw_efb_enc(p.fmt, o);
	*e = (*e & ~p.wmask) | (nv & p.wmask);
}

void sw_pe_quad(gx_quad* q)
{
	const sw_pe_t& p = sw_pe;
	//quads start on even lines : pixels 0 1 even , 2 3 odd
	u32 m = q->mask & ((p.lines & 2 ? 3 : 0) | (p.lines & 1 ? 12 : 0));
	if (!m)
		return;
	if (p.early && p.zen)
	{
		m = zquad(q, q->z, m);
		if (!m)
			return;
	}
	q->mask = m;
	gx_quad_out o;
	if (sw_shade_hook)
		sw_shade_hook(q, &o);
	else
		tev_shade(sw_tev, sw_tex, q, &o);
	m &= o.mask;
	if (!p.early && p.zen)
		m = zquad(q, o.z, m);
	for (u32 i = 0; i < 4; i++)
		if (m >> i & 1)
			pixel((u32)(q->x + GX_QUAD_PX(i)), (u32)(q->y + GX_QUAD_PY(i)), o.c[i], o.z[i]);
}
