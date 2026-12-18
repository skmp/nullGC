//fog unit , see fog.h
#include "fog.h"
#include "gc/gx/gx_regs.h"

//2^-x , x 8 fraction bits
const u8 gx_fog_exp[256] = {
	255,
	254,
	254,
	253,
	252,
	252,
	251,
	250,
	250,
	249,
	248,
	248,
	247,
	246,
	246,
	245,
	244,
	244,
	243,
	242,
	242,
	241,
	240,
	240,
	239,
	238,
	238,
	237,
	236,
	236,
	235,
	234,
	234,
	233,
	233,
	232,
	231,
	231,
	230,
	229,
	229,
	228,
	228,
	227,
	226,
	226,
	225,
	225,
	224,
	223,
	223,
	222,
	222,
	221,
	220,
	220,
	219,
	219,
	218,
	217,
	217,
	216,
	216,
	215,
	214,
	214,
	213,
	213,
	212,
	212,
	211,
	210,
	210,
	209,
	209,
	208,
	208,
	207,
	206,
	206,
	205,
	205,
	204,
	204,
	203,
	203,
	202,
	201,
	201,
	200,
	200,
	199,
	199,
	198,
	198,
	197,
	197,
	196,
	196,
	195,
	195,
	194,
	193,
	193,
	192,
	192,
	191,
	191,
	190,
	190,
	189,
	189,
	188,
	188,
	187,
	187,
	186,
	186,
	185,
	185,
	184,
	184,
	183,
	183,
	182,
	182,
	181,
	181,
	180,
	180,
	179,
	179,
	178,
	178,
	177,
	177,
	176,
	176,
	175,
	175,
	175,
	174,
	174,
	173,
	173,
	172,
	172,
	171,
	171,
	170,
	170,
	169,
	169,
	169,
	168,
	168,
	167,
	167,
	166,
	166,
	165,
	165,
	164,
	164,
	164,
	163,
	163,
	162,
	162,
	161,
	161,
	160,
	160,
	160,
	159,
	159,
	158,
	158,
	157,
	157,
	157,
	156,
	156,
	155,
	155,
	155,
	154,
	154,
	153,
	153,
	152,
	152,
	152,
	151,
	151,
	150,
	150,
	150,
	149,
	149,
	148,
	148,
	148,
	147,
	147,
	146,
	146,
	146,
	145,
	145,
	144,
	144,
	144,
	143,
	143,
	142,
	142,
	142,
	141,
	141,
	141,
	140,
	140,
	139,
	139,
	139,
	138,
	138,
	138,
	137,
	137,
	136,
	136,
	136,
	135,
	135,
	135,
	134,
	134,
	134,
	133,
	133,
	132,
	132,
	132,
	131,
	131,
	131,
	130,
	130,
	130,
	129,
	129,
	129,
	128,
	127,
};

static INLINE u32 bits(u32 v)
{
	return v ? 32 - (u32)__builtin_clz(v) : 0;
}

void gx_fog_setup(gx_fog* f, const gx_snap* st)
{
	const u32* bp = st->bp;
	u32 a = bp[BP_FOG0], c = bp[BP_FOG0 + 3];
	f->type = (c >> 21) & 7;
	f->ortho = (c >> 20) & 1;
	f->as = (a >> 19) & 1;
	f->ae = (s32)(a >> 11 & 0xFF);
	f->am = f->ae ? 2048 + (a & 0x7FF) : 0;
	f->cs = (c >> 19) & 1;
	f->ce = (s32)(c >> 11 & 0xFF);
	f->cm = c & 0x7FFFF ? 2048 + (c & 0x7FF) : 0;
	f->b = bp[BP_FOG0 + 1] & 0xFFFFFF;
	f->bsh = bp[BP_FOG0 + 2] & 31;
	f->range = (bp[BP_FOG_RANGE] >> 10) & 1;
	f->center = (s32)(bp[BP_FOG_RANGE] & 0x3FF);
	f->k[0] = 256;
	for (u32 i = 0; i < 10; i++)
		f->k[i + 1] = (bp[BP_FOG_RANGE_K + i / 2] >> ((i & 1) * 12)) & 0xFFF;
	u32 fc = bp[BP_FOG_COLOR];
	f->clr[0] = (fc >> 16) & 255;
	f->clr[1] = (fc >> 8) & 255;
	f->clr[2] = fc & 255;
}

//m *= v , cut to 12 bits , *e : the exponent , held to at most 255 (m kept) , below 0 it's kept
static INLINE u32 mul12(u32 m, u32 v, s32* e)
{
	u32 p = m * v, n = bits(p);
	*e += (s32)n - 12;
	if (*e > 255)
		*e = 255;
	return n > 12 ? p >> (n - 12) : p << (12 - n);
}

//ze - c , 11 bits
static u32 fog_sub(const gx_fog* f, u32 m, s32 e)
{
	u32 hm = m, hs = f->as, lm = f->cm, ls = f->cs ^ 1;
	s32 he = m ? e : -1000, le = lm ? f->ce : -1000;
	bool sw = le > he || (le == he && lm > hm);
	if (sw)
	{
		u32 t = hm;
		hm = lm, lm = t;
		t = hs, hs = ls, ls = t;
		s32 te = he;
		he = le, le = te;
	}
	if (!hm)
		return 0;
	u32 d = (u32)(he - le), x = hm << 3, y = lm << 3;
	if (d > 15)
		y = y != 0;
	else
		y = y >> d | ((y & ((1u << d) - 1)) != 0);
	u32 s = ls ? x - y : x + y;
	bool cy = s >= 4096 << 3;
	if (cy && (s & 7) == 7)
		s++;
	//a carry out of exponent 255 : 0 . a difference whose exponent drops below 0 wraps : 2047 when positive
	if ((cy && he == 255) || !s)
		return 0;
	s32 er = he + (s32)bits(s) - 15;
	if (lm && hs != ls && er < 0)
		return hs ? 0 : 2047;
	if (hs)
		return 0;
	s32 sh = he - 130;
	u32 r = sh >= 0 ? s << (sh > 11 ? 11 : sh) : -sh > 31 ? 0
	                                                      : s >> -sh;
	return r > 2047 ? 2047 : r;
}

u32 gx_fog_factor(const gx_fog* f, s32 x, s32 ofs_x, u32 z)
{
	u32 m = f->am, r;
	s32 e = f->ae;
	if (f->ortho)
	{
		u32 n = bits(z);
		e += n > 12 ? (s32)n - 36 : -24;
		m = mul12(m, n > 12 ? z >> (n - 12) : z, &e);
		if (e <= 0)
			m = 0;
	}
	else
	{
		u32 den = (f->b - (z >> f->bsh)) & 0xFFFFFF, n = bits(den);
		if (den)
		{
			u32 dm = n > 12 ? den >> (n - 12) : den << (12 - n);
			e += 13 - (s32)n;
			m = mul12(m, ((1u << 24) / dm + 1) >> 1, &e);
		}
		else
			e = e + 127 > 255 ? 255 : e + 127;//a 2^127 , not an infinity (fit)
	}
	if (f->range)
	{
		s32 d = (x | 1) + ofs_x - f->center;
		d = d < 0 ? -d : d;
		u32 i = (u32)d >> 5, t = (u32)d & 31;
		u32 k = i > 9 ? f->k[10] : (f->k[i] * (32 - t) + f->k[i + 1] * t + 16) >> 5;
		if (k)
		{
			e -= 8;
			m = mul12(m, k, &e);
		}
		else
			e -= 12;//0 works as 1/4096
	}
	//ze's exponent is held at >= 0 , m kept ; e 0 w/ a 0 fraction is 0
	if (m)
	{
		if (e < 0)
			e = 0;
		if (!e && m == 2048)
			m = 0;
	}
	r = fog_sub(f, m, e);
	u32 o;
	if (f->type < 4)
		o = f->type ? r >> 3 : 0;
	else
	{
		if (f->type & 2)
			r = 2047 - r;
		if (f->type & 1)
			r = r * (r + (r >> 10)) >> 11;
		o = (u32)gx_fog_exp[r & 255] >> (r >> 8);
		if (f->type < 6)
			o = 255 - o;
	}
	return o + (o >> 7);
}
