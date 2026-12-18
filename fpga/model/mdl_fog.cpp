//fog factor : gx_fog_factor (setup/fog.h) w/ the fewest bits : 12 bit mantissas , the exponent signed 10 bits , the
//reciprocal a 256 x 16 rom . the products : a R , the range factor's lerp and product , f^2 , the rom's slope
#include "mdl.h"
#include "gc/gx/setup/fog.h"

//round(2^23 / dm) , dm 2048 - 4095 : bases w/ 4 fraction bits , the slope is the difference of two neighbours (end 32775) .
//17 bits , the top one is the inverse of the next and not stored
static const u16 rcp_rom[256] = {
	0x0000,
	0xFF00,
	0xFE00,
	0xFD13,
	0xFC10,
	0xFB20,
	0xFA23,
	0xF93D,
	0xF842,
	0xF755,
	0xF667,
	0xF57A,
	0xF492,
	0xF3A6,
	0xF2C1,
	0xF1DD,
	0xF0F9,
	0xF015,
	0xEF34,
	0xEE57,
	0xED7B,
	0xEC9D,
	0xEBC5,
	0xEAEA,
	0xEA1A,
	0xE940,
	0xE86B,
	0xE79A,
	0xE6CA,
	0xE5FA,
	0xE52D,
	0xE460,
	0xE394,
	0xE2CC,
	0xE202,
	0xE13E,
	0xE078,
	0xDFB0,
	0xDEF3,
	0xDE2F,
	0xDD67,
	0xDCB9,
	0xDBF0,
	0xDB35,
	0xDA7D,
	0xD9C1,
	0xD909,
	0xD853,
	0xD79B,
	0xD6E6,
	0xD636,
	0xD580,
	0xD4CD,
	0xD41F,
	0xD370,
	0xD2C0,
	0xD216,
	0xD165,
	0xD0BD,
	0xD011,
	0xCF6F,
	0xCEC5,
	0xCE1F,
	0xCD77,
	0xCCD5,
	0xCC31,
	0xCB8F,
	0xCAEC,
	0xCA4C,
	0xC9AC,
	0xC90D,
	0xC873,
	0xC7D5,
	0xC73A,
	0xC6A0,
	0xC606,
	0xC56E,
	0xC4D6,
	0xC43E,
	0xC3A8,
	0xC313,
	0xC280,
	0xC1EB,
	0xC15A,
	0xC0C6,
	0xC03A,
	0xBFA6,
	0xBF1A,
	0xBE8A,
	0xBDFD,
	0xBD70,
	0xBCE2,
	0xBC5D,
	0xBBD0,
	0xBB43,
	0xBABF,
	0xBA37,
	0xB9AF,
	0xB920,
	0xB8A3,
	0xB81F,
	0xB790,
	0xB710,
	0xB690,
	0xB610,
	0xB590,
	0xB510,
	0xB490,
	0xB410,
	0xB390,
	0xB310,
	0xB290,
	0xB211,
	0xB1AF,
	0xB120,
	0xB0A1,
	0xB03F,
	0xAFB0,
	0xAF46,
	0xAEC0,
	0xAE5A,
	0xADDC,
	0xAD6C,
	0xACF2,
	0xAC7E,
	0xAC0E,
	0xAB92,
	0xAB25,
	0xAAB2,
	0xAA40,
	0xA9D0,
	0xA95E,
	0xA8F0,
	0xA880,
	0xA813,
	0xA7A2,
	0xA739,
	0xA6C7,
	0xA65F,
	0xA5F0,
	0xA586,
	0xA51A,
	0xA4B2,
	0xA447,
	0xA3DF,
	0xA376,
	0xA30D,
	0xA2A7,
	0xA23F,
	0xA1D6,
	0xA171,
	0xA10F,
	0xA0A6,
	0xA044,
	0x9FE0,
	0x9F7D,
	0x9F19,
	0x9EB5,
	0x9E55,
	0x9DF3,
	0x9D90,
	0x9D30,
	0x9CD0,
	0x9C70,
	0x9C10,
	0x9BB0,
	0x9B55,
	0x9AF4,
	0x9A9A,
	0x9A3C,
	0x99DC,
	0x9984,
	0x9926,
	0x98CE,
	0x9870,
	0x9815,
	0x97BB,
	0x9763,
	0x9706,
	0x96B0,
	0x9657,
	0x95FF,
	0x95A5,
	0x9551,
	0x94F9,
	0x94A0,
	0x944B,
	0x93F6,
	0x93A0,
	0x934B,
	0x92F6,
	0x92A0,
	0x9254,
	0x91FA,
	0x91AB,
	0x9156,
	0x9106,
	0x90B0,
	0x9064,
	0x9010,
	0x8FC0,
	0x8F6E,
	0x8F1E,
	0x8ECE,
	0x8E80,
	0x8E30,
	0x8DE0,
	0x8D94,
	0x8D44,
	0x8CF7,
	0x8CAA,
	0x8C5D,
	0x8C10,
	0x8BC4,
	0x8B77,
	0x8B2B,
	0x8AE3,
	0x8A94,
	0x8A4C,
	0x8A00,
	0x89B4,
	0x896C,
	0x8922,
	0x88DA,
	0x8890,
	0x8847,
	0x87FE,
	0x87B8,
	0x876E,
	0x8728,
	0x86E0,
	0x8699,
	0x8651,
	0x860F,
	0x85C4,
	0x8581,
	0x853D,
	0x84F5,
	0x84B1,
	0x846D,
	0x8429,
	0x83E1,
	0x83A1,
	0x835D,
	0x831A,
	0x82D7,
	0x8290,
	0x8250,
	0x8210,
	0x81C7,
	0x818F,
	0x8147,
	0x810F,
	0x80C7,
	0x808F,
	0x804F,
};
static INLINE u32 rom(u32 i)
{
	return i > 255 ? 32775 : rcp_rom[i] | (u32)(~rcp_rom[i] >> 15 & 1) << 16;
}
static u32 rcp12(u32 dm)
{
	u32 b = rom(dm >> 3 & 255);
	return (b * 8 - (u32)mul(MU_FOG, b - rom((dm >> 3 & 255) + 1), -9, dm & 7, -3)) >> 7;
}

static INLINE u32 bits(u32 v)
{
	return v ? 32 - (u32)__builtin_clz(v) : 0;
}
//the top 12 bits , *n : how many it has
static INLINE u32 top12(u32 v, u32* n)
{
	*n = bits(v);
	return *n > 12 ? v >> (*n - 12) : v << (12 - *n);
}

//ze - c : 2 guard bits and a sticky one , a 16 bit sum , rounded up only on a carry w/ all 3 set . 11 bits . a carry out
//of exponent 255 : 0 , a difference whose exponent goes under 0 wraps : 2047 when positive
static u32 fsub(const gx_fog* f, u32 m, s32 e)
{
	u32 cm = f->cm, cs = f->cs ^ 1;
	s32 ce = f->ce;
	bool sw = !m || (cm && (ce > e || (ce == e && cm > m)));
	u32 hm = sw ? cm : m, hs = sw ? cs : f->as, lm = sw ? m : cm, ls = sw ? f->as : cs;
	s32 he = sw ? ce : e;
	u32 d = (u32)(he - (sw ? e : ce));
	if (!hm)
		return 0;
	u32 y = lm << 3;
	y = !lm ? 0 : d > 15 ? 1
	                     : y >> d | ((y & ((1u << d) - 1)) != 0);
	u32 s = cutu(ls ? (hm << 3) - y : (hm << 3) + y, 16);
	bool cy = s >> 15;
	if (cy && (s & 7) == 7)
		s = cutu(s + 1, 16);
	if ((cy && he == 255) || !s)
		return 0;
	s32 er = he + (s32)bits(s) - 15;
	if (lm && hs != ls && er < 0)
		return hs ? 0 : 2047;
	if (hs)
		return 0;
	//2^(he - 130) : he over 141 is past 2047 , under 114 nothing is left
	u32 r = he > 141 ? 2047 : he >= 130  ? s << (he - 130)
	                          : he < 114 ? 0
	                                     : s >> (130 - he);
	return r > 2047 ? 2047 : r;
}

//exponents : signed 10 bits , products held to at most 255
static INLINE s32 ecap(s32 e)
{
	return e > 255 ? 255 : e;
}

u32 mdl_fog_factor(const gx_fog* f, s32 x, s32 ofs_x, u32 z)
{
	u32 m = f->am, n, r;
	s32 e;
	if (f->ortho)
	{
		u32 zm = top12(z, &n), p = (u32)mul(MU_FOG, m, -12, zm, -12);
		m = p >> 23 ? p >> 12 : p >> 11;
		e = ecap(f->ae + (s32)n - 25 + (s32)(p >> 23));
		if (e <= 0)
			m = 0;
	}
	else
	{
		//24 bits , wraps , the top 12 of it . 0 : a 2^127
		u32 dm = top12(cutu(f->b - (z >> f->bsh), 24), &n);
		if (n)
		{
			u32 p = (u32)mul(MU_FOG, m, -12, rcp12(dm), -13);
			m = p >> 23 ? p >> 12 : p >> 11;
			e = ecap(f->ae + 24 - (s32)n + (s32)(p >> 23));
		}
		else
			e = ecap(f->ae + 127);
	}
	if (f->range)
	{
		//|distance| 9 bits , saturated
		s32 d = (x | 1) + ofs_x - f->center;
		d = d < 0 ? -d : d;
		d = d > 320 ? 320 : d;
		u32 i = (u32)d >> 5, t = (u32)d & 31;
		u32 k = f->k[i] + (u32)(((s32)mul(MU_FOG, (s32)f->k[i < 10 ? i + 1 : 10] - (s32)f->k[i], 13, t, -5) + 16) >> 5);
		if (k)
		{
			u32 kn, km = top12(k, &kn), p = (u32)mul(MU_FOG, m, -12, km, -12);
			m = p >> 23 ? p >> 12 : p >> 11;
			e = ecap(e + (s32)kn - 9 + (s32)(p >> 23));
		}
		else//0 works as 1/4096 , 1/16 of the last bit
			e -= 12;
	}
	//held at >= 0 , e 0 w/ a 0 fraction is 0 : 8 bits into the sum
	if (e < 0)
		e = 0;
	if (!e && m == 2048)
		m = 0;
	r = fsub(f, m, e);
	u32 o;
	if (f->type < 4)
		o = f->type ? r >> 3 : 0;
	else
	{
		if (f->type & 2)
			r = 2047 - r;
		if (f->type & 1)
			r = (u32)mul(MU_FOG, r, -11, r + (r >> 10), -12) >> 11;
		//256 x 7 : the 8th bit is set but for the last entry
		u32 i = r & 255, v = (gx_fog_exp[i] & 127) | (u32)(i != 255) << 7;
		o = v >> (r >> 8);
		if (f->type < 6)
			o = 255 - o;
	}
	return o + (o >> 7);
}
