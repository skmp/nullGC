//efb copies , BP_COPY (0x52) w/ the copy regs :
//  0x49 source x (0-9) , y (10-19) ; 0x4A width-1 , height-1 (same) ; 0x4B destination >> 5 ;
//  0x4D destination stride (32 byte units : a line of the xfb / a row of texture blocks) ;
//  0x4E xfb y scale (256 / scale , 9 bits) ; 0x4F/0x50 clear color (a r / g b) ; 0x51 clear z ;
//  0x53/0x54 vertical filter , 7 6 bit coefficients (0x53 : c0-c3 , 0x54 : c4-c6)
//BP_COPY : 0 clamp top , 1 clamp bottom , 3 r instead of y (i formats) , 4-6 texture format , 7-8 gamma (1.0 1.7 2.2
//  2.2) , 9 2x box downscale (texture) , 10 y scale (xfb) , 11 clear , 12-13 field mode , 14 to the xfb (else a
//  texture) . 15 16 do nothing on a wii . color copies of rgb8 and rgba6 are what a wii does , measured (docs/hw/
//  GX_RASTER.md) , (*) : not measured
//
//source : the efb color in the BP_PE_CTRL format as r g b a 8 bit , or the z buffer when the format is z24
//(the sdk switches BP_PE_CTRL to z24 around a z copy) , z as color : r = z 23-16 , g = 15-8 , b = 7-0 , a = 255 , the
//efb's z words as they are (a z16 efb's sample words too , gx_efb.h) , then the color path below w/o y u v (measured)
//color , in this order :
//  vertical filter : ((prev (c0 + c1) + this (c2 + c3 + c4) + next (c5 + c6)) >> 6) & 511 , then at most 255 , on r g b ,
//    the line above/below clamped to the rect when bit 0/1 is set (else the efb line ; outside the efb the nearest (*) ,
//    undefined on a wii) ; 0 0 21 22 21 0 0 is the identity . alpha is not filtered . an odd h reads some stale lines
//    (filt_lines , stale_col) . rgb565_z16 (measured) : the taps read (line , sample) (-1 , 1) (-1 , 2) (0 , 0) (0 , 1)
//    (0 , 2) (+1 , 0) (+1 , 1) , the 264 lines (outside : the nearest (*)) , alpha 255
//  gamma on r g b (round (255 (c / 255) ^ (1 / g)) tables)
//  y u v (bt.601 studio range) : xfb , and the i formats w/o bit 3 (y in r)
//  xfb : yuyv per pixel pair (y0 u y1 v bytes) , u v (left + 2 even + odd) >> 2 , left the pixel before the pair , the
//    even one again for the first pair
//    w/ y scale lines = (h - 1) * 256 / s + 1 , line i : t = i s , source lines t >> 8 and the next (the last one again) ,
//    (a (256 - (t & 255)) + b (t & 255) + 128) >> 8 on the bytes . field mode (bits 12-13) : 0 every line , 1 none , 2 the
//    even , 3 the odd lines of that , one stride apart (fit , one rect size) ; texture copies w/ field bits blocked
//    a wii's gp , here as progressive (*)
//  texture : w/ bit 9 the box filter , (a + b + c + d) >> 2 of the stored 8 bit values (y u v , not r g b) , then the
//    format's bits
//the source grid and the ring (measured , docs/hw/GX_RASTER.md) : a copy reads a grid of whole output blocks (x 2 w/ the
//box filter) , xfb : the width rounded up to 16 , h lines . the copy unit keeps a ring of 2 tiles of 16x16 pixels (r g b
//a or y u v a after the filter , gamma , y u v , xfb : even y u' v' a , odd y 0 0 a) that is never cleared : the grid is
//walked in 16x16 tiles , strip major , tile n w/ ring tile n & 1 , a pixel in the rect is stored there , one outside it
//(the block padding , xfb past w) takes what an earlier tile or copy left . odd source x : read from x & ~1 , grid
//column min(w , 16) - 1 isn't stored (fit only) . z copies go through it the same way (*)
//texture blocks : 4 bpp 8x8 , 8 bpp 8x4 , 16 bpp 4x4 , rgba8 4x4 as 32 bytes a r + 32 bytes g b , a row of blocks
//every stride bytes , written in 16 pixel wide strips left to right , each strip's block rows top to bottom (a
//stride narrower than a row : the last write stays , measured w/ 4 wide blocks , 8 wide (*)) , then
//tex_ram_written . formats , x : y or r :
//  0 x4 , 1 x8 , 2 a4x4 , 3 a8x8 , 4 rgb565 , 5 rgb5a3 , 6 rgba8 , 7 a8
//  z (measured) : bits 4-6 the same formats on (z 23-16 , 15-8 , 7-0 , 255) , bit 3 does nothing , no y u v (the sdk's
//  z8 , z16 , z8m , z8l , z16l codes 1 3 9 10 12 are i8 , ia8 (ff:r) , i8 , ia4 (f:r) , rgb565)
//clear (bit 11) : after the copy the source rect from x & ~1 , its width rounded up to a multiple of 4 , gets the clear
//color (BP_PE_CTRL format , the color/alpha update bits of BP_BLEND apply) and the clear z when BP_ZMODE has the
//test and update bits and the clear z passes the test (z off : none , measured) . an odd h clears a different shape
//at the bottom , an odd y w/ an even h another one (sw_clear_row) . rgb565_z16 (measured) : on line pairs , both
//lines get what the even line's old samples give (color , z per sample , gx_zcomp of the clear z)
//fast path (not --gx-sw-generic) : the grid by lines , each efb line the copy reads decoded once (only the columns it
//reads) , each source line filtered once (filt_row : filt for a run of x) ; gx_swfast_test checks it against the pixel
//by pixel path
#include "sw_int.h"
#include "gc/gx/gx_cp.h"
#include "gc/mem/gmem.h"

//round (255 * (i / 255) ^ (1 / g)) , generated : [int(255 * (i / 255) ** (1 / g) + 0.5) for i in range(256)]
static const u8 gamma17[256] = {
	0,
	10,
	15,
	19,
	22,
	25,
	28,
	31,
	33,
	36,
	38,
	40,
	42,
	44,
	46,
	48,
	50,
	52,
	54,
	55,
	57,
	59,
	60,
	62,
	64,
	65,
	67,
	68,
	70,
	71,
	72,
	74,
	75,
	77,
	78,
	79,
	81,
	82,
	83,
	84,
	86,
	87,
	88,
	89,
	91,
	92,
	93,
	94,
	95,
	97,
	98,
	99,
	100,
	101,
	102,
	103,
	105,
	106,
	107,
	108,
	109,
	110,
	111,
	112,
	113,
	114,
	115,
	116,
	117,
	118,
	119,
	120,
	121,
	122,
	123,
	124,
	125,
	126,
	127,
	128,
	129,
	130,
	131,
	132,
	133,
	134,
	135,
	135,
	136,
	137,
	138,
	139,
	140,
	141,
	142,
	143,
	144,
	144,
	145,
	146,
	147,
	148,
	149,
	150,
	150,
	151,
	152,
	153,
	154,
	155,
	156,
	156,
	157,
	158,
	159,
	160,
	160,
	161,
	162,
	163,
	164,
	164,
	165,
	166,
	167,
	168,
	168,
	169,
	170,
	171,
	172,
	172,
	173,
	174,
	175,
	175,
	176,
	177,
	178,
	178,
	179,
	180,
	181,
	181,
	182,
	183,
	184,
	184,
	185,
	186,
	187,
	187,
	188,
	189,
	190,
	190,
	191,
	192,
	192,
	193,
	194,
	195,
	195,
	196,
	197,
	197,
	198,
	199,
	199,
	200,
	201,
	202,
	202,
	203,
	204,
	204,
	205,
	206,
	206,
	207,
	208,
	208,
	209,
	210,
	210,
	211,
	212,
	212,
	213,
	214,
	214,
	215,
	216,
	216,
	217,
	218,
	218,
	219,
	220,
	220,
	221,
	222,
	222,
	223,
	224,
	224,
	225,
	226,
	226,
	227,
	227,
	228,
	229,
	229,
	230,
	231,
	231,
	232,
	233,
	233,
	234,
	234,
	235,
	236,
	236,
	237,
	238,
	238,
	239,
	239,
	240,
	241,
	241,
	242,
	242,
	243,
	244,
	244,
	245,
	245,
	246,
	247,
	247,
	248,
	248,
	249,
	250,
	250,
	251,
	251,
	252,
	253,
	253,
	254,
	254,
	255,
};
static const u8 gamma22[256] = {
	0,
	21,
	28,
	34,
	39,
	43,
	46,
	50,
	53,
	56,
	59,
	61,
	64,
	66,
	68,
	70,
	72,
	74,
	76,
	78,
	80,
	82,
	84,
	85,
	87,
	89,
	90,
	92,
	93,
	95,
	96,
	98,
	99,
	101,
	102,
	103,
	105,
	106,
	107,
	109,
	110,
	111,
	112,
	114,
	115,
	116,
	117,
	118,
	119,
	120,
	122,
	123,
	124,
	125,
	126,
	127,
	128,
	129,
	130,
	131,
	132,
	133,
	134,
	135,
	136,
	137,
	138,
	139,
	140,
	141,
	142,
	143,
	144,
	144,
	145,
	146,
	147,
	148,
	149,
	150,
	151,
	151,
	152,
	153,
	154,
	155,
	156,
	156,
	157,
	158,
	159,
	160,
	160,
	161,
	162,
	163,
	164,
	164,
	165,
	166,
	167,
	167,
	168,
	169,
	170,
	170,
	171,
	172,
	173,
	173,
	174,
	175,
	175,
	176,
	177,
	178,
	178,
	179,
	180,
	180,
	181,
	182,
	182,
	183,
	184,
	184,
	185,
	186,
	186,
	187,
	188,
	188,
	189,
	190,
	190,
	191,
	192,
	192,
	193,
	194,
	194,
	195,
	195,
	196,
	197,
	197,
	198,
	199,
	199,
	200,
	200,
	201,
	202,
	202,
	203,
	203,
	204,
	205,
	205,
	206,
	206,
	207,
	207,
	208,
	209,
	209,
	210,
	210,
	211,
	212,
	212,
	213,
	213,
	214,
	214,
	215,
	215,
	216,
	217,
	217,
	218,
	218,
	219,
	219,
	220,
	220,
	221,
	221,
	222,
	223,
	223,
	224,
	224,
	225,
	225,
	226,
	226,
	227,
	227,
	228,
	228,
	229,
	229,
	230,
	230,
	231,
	231,
	232,
	232,
	233,
	233,
	234,
	234,
	235,
	235,
	236,
	236,
	237,
	237,
	238,
	238,
	239,
	239,
	240,
	240,
	241,
	241,
	242,
	242,
	243,
	243,
	244,
	244,
	245,
	245,
	246,
	246,
	247,
	247,
	248,
	248,
	249,
	249,
	249,
	250,
	250,
	251,
	251,
	252,
	252,
	253,
	253,
	254,
	254,
	255,
	255,
};

static INLINE void rgb_yuv(const u8 c[4], u8 yuv[3])
{
	s32 r = c[0], g = c[1], b = c[2];
	yuv[0] = (u8)((66 * r + 129 * g + 25 * b + 4224) >> 8);
	yuv[1] = (u8)((112 * b - 38 * r - 74 * g + 32896) >> 8);
	yuv[2] = (u8)((112 * r - 94 * g - 18 * b + 32896) >> 8);
}

void sw_rgb_yuv(const u8 c[4], u8 yuv[3])
{
	rgb_yuv(c, yuv);
}

static u32 c_fmt;
static bool c_z;
static s32 c_x0, c_y0, c_x1, c_y1;//source rect , inclusive , x0 even (the rect's x & ~1)
static bool c_odd;//the rect's x is odd
static u32 c_wp, c_wc, c_wn;//filter weights
static u32 c_f[7];//the coefficients (rgb565_z16)
static bool c_ct, c_cb;
static const u8* c_gt;//gamma table , 0 : none
//odd h w/ a vertical filter (the stale line buffer) : on , the last 16 line tile's first row (from y) , the top clamp
//w/ ts 0 , the last row's columns below from line c_sl at x + 4 (n even) , the width the rule sees (tex w , xfb pw) ,
//an xfb copy
static bool c_st, c_t0, c_sn, c_xfb;
static s32 c_ts, c_sl, c_sw, c_n;

static INLINE s32 clampi(s32 v, s32 lo, s32 hi)
{
	return v < lo ? lo : v > hi ? hi
	                            : v;
}

//the source words : the z ones in format z24 (read as rgb8)
static INLINE const u32* src_w()
{
	return c_z ? SW_EFB_Z : sw_efb;
}

static void src_c(s32 x, s32 y, u8 c[4])
{
	sw_efb_dec(c_fmt, src_w()[clampi(y, 0, SW_EFB_H - 1) * SW_EFB_W + clampi(x, 0, SW_EFB_W - 1)], c);
}

//rgb565_z16 : the 3 samples of pixel (x , y) , r g b
static void src_f2(s32 x, s32 y, u8 c[3][4])
{
	u32 v[3];
	gx_f2_get(sw_efb + gx_f2_idx((u32)clampi(x, 0, SW_EFB_W - 1), (u32)clampi(y, 0, GX_F2_H - 1)), v);
	for (u32 k = 0; k < 3; k++)
		sw_efb_dec_i(SW_PF_RGB565, v[k], c[k]);
}

//the lines the vertical filter reads above / below line y . odd h (c_st) : the last tile's first row reads line y - 2
//above w/ the bottom clamp (but the top clamp w/ ts 0) , w/ the top clamp and ts 0 the last row reads itself below
static INLINE void filt_lines(s32 y, s32* yp, s32* yn)
{
	*yp = y - 1;
	*yn = y + 1;
	if (c_ct && *yp < c_y0)
		*yp = c_y0;
	if (c_cb && *yn > c_y1)
		*yn = c_y1;
	if (!c_st)
		return;
	if (y == c_y0 + c_ts && c_cb && !c_t0)
		*yp = y - 2;
	if (y == c_y1 && c_t0)
		*yn = y;
}

//odd h , n even : column j (from x & ~1) of the last row reads below from line c_sl at x + 4 , j & 15 in 0 1 4 5 8 9 ,
//the pair + 5 in the width . n 8 texture copies : pair 0 of a strip only for ts 0 , or ts 16 in strip 0
static INLINE bool stale_col(s32 j)
{
	if (!c_sn || (j & 15) >= 10 || (j & 2) || (j & ~1) + 5 >= c_sw)
		return false;
	return c_n != 8 || (j & 15) >= 2 || c_xfb || c_ts == 0 || (c_ts == 16 && j < 16);
}

//one source pixel through the vertical filter
static void filt(s32 x, s32 y, u8 c[4])
{
	s32 yp, yn, xn = x;
	filt_lines(y, &yp, &yn);
	if (c_fmt == SW_PF_RGB565)
	{
		u8 sp[3][4], sc[3][4], sn[3][4];
		src_f2(x, yp, sp);
		src_f2(x, y, sc);
		src_f2(x, yn, sn);
		for (u32 i = 0; i < 3; i++)
		{
			u32 v = sp[1][i] * c_f[0] + sp[2][i] * c_f[1] + sc[0][i] * c_f[2] + sc[1][i] * c_f[3] + sc[2][i] * c_f[4] + sn[0][i] * c_f[5] + sn[1][i] * c_f[6];
			v = (v >> 6) & 511;
			c[i] = (u8)(v > 255 ? 255 : v);
		}
		c[3] = 255;
		return;
	}
	if (y == c_y1 && stale_col(x - c_x0))
		yn = c_sl, xn = x + 4;
	u8 p[4], n[4];
	src_c(x, yp, p);
	src_c(x, y, c);
	src_c(xn, yn, n);
	for (u32 i = 0; i < 3; i++)
	{
		u32 v = ((p[i] * c_wp + c[i] * c_wc + n[i] * c_wn) >> 6) & 511;
		c[i] = (u8)(v > 255 ? 255 : v);
	}
}

//decoded efb lines (r g b a) , line y holds columns c_dx0 .. c_dx1 when c_lgen[y] is this copy's c_gen
static u8 c_dec[SW_EFB_PIX][4];
static u32 c_gen, c_lgen[SW_EFB_H];
static s32 c_dx0, c_dx1;
//line buffers : source pixels , their y u v
#define C_ROW 2080
static u8 c_ra[C_ROW][4], c_rb[C_ROW][4];

//a new copy reading x in [xa , xb]
static void dec_start(s32 xa, s32 xb)
{
	if (++c_gen == 0)
	{
		memset(c_lgen, 0, sizeof(c_lgen));
		c_gen = 1;
	}
	c_dx0 = clampi(xa, 0, SW_EFB_W - 1);
	c_dx1 = clampi(xb, 0, SW_EFB_W - 1);
}

//efb line y (in the efb) decoded
static const u8 (*dec_line(s32 y))[4]
{
	u8(*d)[4] = c_dec + y * SW_EFB_W;
	if (c_lgen[y] != c_gen)
	{
		const u32* e = src_w() + y * SW_EFB_W;
		switch (c_fmt)
		{
		case SW_PF_RGBA6:
			for (s32 x = c_dx0; x <= c_dx1; x++)
				sw_efb_dec_i(SW_PF_RGBA6, e[x], d[x]);
			break;
		case SW_PF_RGB565:
			for (s32 x = c_dx0; x <= c_dx1; x++)
				sw_efb_dec_i(SW_PF_RGB565, e[x], d[x]);
			break;
		default:
			for (s32 x = c_dx0; x <= c_dx1; x++)
				sw_efb_dec_i(SW_PF_RGB8, e[x], d[x]);
			break;
		}
		c_lgen[y] = c_gen;
	}
	return d;
}

//filt(xa + i , y , out[i]) for i < n
static void filt_row(s32 xa, s32 y, u32 n, u8 (*out)[4])
{
	if (c_fmt == SW_PF_RGB565)
	{
		for (u32 i = 0; i < n; i++)
			filt(xa + (s32)i, y, out[i]);
		return;
	}
	s32 yp, yn;
	filt_lines(y, &yp, &yn);
	const u8(*lp)[4] = dec_line(clampi(yp, 0, SW_EFB_H - 1));
	const u8(*lc)[4] = dec_line(clampi(y, 0, SW_EFB_H - 1));
	const u8(*ln)[4] = dec_line(clampi(yn, 0, SW_EFB_H - 1));
	const u8(*ls)[4] = y == c_y1 && c_sn ? dec_line(clampi(c_sl, 0, SW_EFB_H - 1)) : 0;
	//0 0 21 22 21 0 0 : (c 64) >> 6 = c
	bool id = c_wp == 0 && c_wn == 0 && c_wc == 64;
	for (u32 i = 0; i < n; i++)
	{
		s32 x = clampi(xa + (s32)i, 0, SW_EFB_W - 1);
		memcpy(out[i], lc[x], 4);
		if (id)
			continue;
		const u8* pn = ls && stale_col(xa + (s32)i - c_x0) ? ls[clampi(xa + (s32)i + 4, 0, SW_EFB_W - 1)] : ln[x];
		for (u32 j = 0; j < 3; j++)
		{
			u32 v = ((lp[x][j] * c_wp + lc[x][j] * c_wc + pn[j] * c_wn) >> 6) & 511;
			out[i][j] = (u8)(v > 255 ? 255 : v);
		}
	}
}

static void copy_setup(const gx_snap* st, u32 ctrl)
{
	const u32* bp = st->bp;
	c_fmt = sw_fmt(st);
	c_z = c_fmt == SW_PF_Z24;
	c_x0 = (s32)(bp[BP_COPY_SRC] & 0x3FF);
	c_y0 = (s32)((bp[BP_COPY_SRC] >> 10) & 0x3FF);
	c_x1 = c_x0 + (s32)(bp[BP_COPY_SIZE] & 0x3FF);
	c_odd = c_x0 & 1;
	c_y1 = c_y0 + (s32)((bp[BP_COPY_SIZE] >> 10) & 0x3FF);
	u32 f0 = bp[BP_COPY_FILTER0], f1 = bp[BP_COPY_FILTER1];
	c_wp = (f0 & 63) + ((f0 >> 6) & 63);
	c_wc = ((f0 >> 12) & 63) + ((f0 >> 18) & 63) + (f1 & 63);
	c_wn = ((f1 >> 6) & 63) + ((f1 >> 12) & 63);
	for (u32 i = 0; i < 7; i++)
		c_f[i] = (i < 4 ? f0 >> (6 * i) : f1 >> (6 * (i - 4))) & 63;
	c_ct = ctrl & 1;
	c_cb = (ctrl >> 1) & 1;
	u32 g = (ctrl >> 7) & 3;
	c_gt = g == 0 ? 0 : g == 1 ? gamma17
	                           : gamma22;
	//odd h w/ a vertical filter : ts the last 16 line tile's first row , t its lines , n = (t + 1) / 2
	s32 h = c_y1 - c_y0 + 1;
	c_xfb = (ctrl >> 14) & 1;
	c_st = !c_z && c_fmt != SW_PF_RGB565 && (h & 1) && (c_wp || c_wn);
	c_ts = (h - 1) & ~15;
	c_n = (h - c_ts + 1) >> 1;
	c_t0 = c_ct && c_ts == 0;
	c_sn = c_st && !c_t0 && !(c_n & 1);
	c_sl = c_y0 + c_ts - (c_cb ? 2 : 1);
	c_sw = 0;
}

static INLINE void gamma(u8 c[4])
{
	if (c_gt)
		for (u32 j = 0; j < 3; j++)
			c[j] = c_gt[c[j]];
}

static INLINE u32 ylerp(u32 a, u32 b, u32 t)
{
	return (a * (256 - t) + b * t + 128) >> 8;
}

//the copy unit's ring : 2 tiles of 16x16 pixels (4 bytes) , never cleared . the source grid of a copy (cw x ch)
static u8 c_ring[2][16][16][4];
#define C_GW 1024
static u8 c_grid[C_GW * C_GW][4];
static u32 c_gw, c_gh;

void sw_copy_ring(u8* get, const u8* set)
{
	if (get)
		memcpy(get, c_ring, sizeof(c_ring));
	if (set)
		memcpy(c_ring, set, sizeof(c_ring));
}

//the walk : 16 pixel wide strips left to right , each top to bottom , tile n w/ ring tile n & 1 . a grid pixel in the
//rect ([0 , w) x [0 , h) , w/o column min(w , 16) - 1 when the source x is odd) goes into the ring , any other takes
//the ring's
static void ring_walk(u32 w, u32 h, bool oddx)
{
	u32 nty = (c_gh + 15) >> 4, ox = oddx ? (w < 16 ? w - 1 : 15) : ~0u;
	for (u32 g = 0; g * 16 < c_gw; g++)
		for (u32 ty = 0; ty < nty; ty++)
		{
			u8(*r)[16][4] = c_ring[(g * nty + ty) & 1];
			u32 x1 = g * 16 + 16 < c_gw ? g * 16 + 16 : c_gw, y1 = ty * 16 + 16 < c_gh ? ty * 16 + 16 : c_gh;
			for (u32 y = ty * 16; y < y1; y++)
				for (u32 x = g * 16; x < x1; x++)
				{
					u8 *p = c_grid[y * c_gw + x], *q = r[y & 15][x & 15];
					if (x < w && y < h && x != ox)
						memcpy(q, p, 4);
					else
						memcpy(p, q, 4);
				}
		}
}

//grid line y of an xfb copy : columns [0 , pw) , even y u' v' a , odd y 0 0 a . u' v' : (left + 2 even + odd) >> 2 ,
//left the pixel before the pair , the even one again for the first pair
static void xfb_row(s32 y, u32 pw, u8 (*o)[4])
{
	if (sw_generic)
		for (u32 x = 0; x < pw; x++)
			filt(c_x0 + (s32)x, y, c_ra[x]);
	else
		filt_row(c_x0, y, pw, c_ra);
	for (u32 x = 0; x < pw; x++)
	{
		gamma(c_ra[x]);
		rgb_yuv(c_ra[x], c_rb[x]);
	}
	const u8* l = c_rb[0];
	for (u32 x = 0; x < pw; x += 2)
	{
		const u8 *a = c_rb[x], *b = c_rb[x + 1];
		o[x][0] = a[0];
		o[x][1] = (u8)((l[1] + 2 * a[1] + b[1]) >> 2);
		o[x][2] = (u8)((l[2] + 2 * a[2] + b[2]) >> 2);
		o[x][3] = c_ra[x][3];
		o[x + 1][0] = b[0];
		o[x + 1][1] = o[x + 1][2] = 0;
		o[x + 1][3] = c_ra[x + 1][3];
		l = b;
	}
}

static void copy_xfb(const gx_snap* st, u32 ctrl)
{
	tex_xfb_copied();
	const u32* bp = st->bp;
	u32 dst = (bp[BP_COPY_DST] << 5) & GX_PA_MASK;
	u32 stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = (u32)(c_x1 - c_x0 + 1), h = (u32)(c_y1 - c_y0 + 1);
	u32 s = 256;
	if ((ctrl >> 10) & 1)
	{
		s = bp[BP_COPY_YSCALE] & 0x1FF;
		if (!s)
			s = 256;
	}
	u32 oh = (h - 1) * 256 / s + 1;
	u32 pw = (w + 1) & ~1u;
	c_gw = (w + 15) & ~15u;
	c_gh = h;
	c_sw = (s32)pw;
	if (!sw_generic)
		dec_start(c_x0, c_x0 + (s32)pw - 1);
	for (u32 y = 0; y < h; y++)
		xfb_row(c_y0 + (s32)y, pw, &c_grid[y * c_gw]);
	ring_walk(w, h, c_odd);
	//field mode : 1 nothing , 2 / 3 the even / odd lines , one stride apart
	u32 fm = (ctrl >> 12) & 3;
	if (fm == 1)
		return;
	for (u32 i = fm ? fm - 2 : 0, k = 0; i < oh; i += fm ? 2 : 1, k++)
	{
		u32 t = i * s, la = dst + k * stride;
		if (!gx_ram_ok(la, c_gw * 2))
			return;
		u32 na = t >> 8, nb = na + 1 < h ? na + 1 : h - 1;
		const u8(*a)[4] = &c_grid[na * c_gw], (*b)[4] = &c_grid[nb * c_gw];
		t &= 255;
		for (u32 x = 0; x < c_gw; x += 2)
		{
			u8 o[4] = { a[x][0], a[x][1], a[x + 1][0], a[x][2] };
			if (t)
			{
				u8 p[4] = { b[x][0], b[x][1], b[x + 1][0], b[x][2] };
				for (u32 k2 = 0; k2 < 4; k2++)
					o[k2] = (u8)ylerp(o[k2], p[k2], t);
			}
			g_w32(la + x * 2, (u32)o[0] << 24 | (u32)o[1] << 16 | (u32)o[2] << 8 | o[3]);
		}
		gmem_dirty(la, c_gw * 2);
	}
}

//gamma , y u v (i formats) : what a texture copy stores of a color pixel
static INLINE void tex_c(bool inten, u8 c[4])
{
	gamma(c);
	if (inten)
		rgb_yuv(c, c);
}

//grid line y of a texture copy , columns [0 , n)
static void tex_row(bool inten, u32 y, u32 n, u8 (*o)[4])
{
	s32 sy = c_y0 + (s32)y;
	if (sw_generic)
		for (u32 x = 0; x < n; x++)
			filt(c_x0 + (s32)x, sy, o[x]);
	else
		filt_row(c_x0, sy, n, o);
	if (c_gt || inten)
		for (u32 x = 0; x < n; x++)
			tex_c(inten, o[x]);
}

//output pixel (ox , oy) from the grid : w/ bit 9 the box filter , (a + b + c + d) >> 2 per byte (z too)
static INLINE void tex_px(bool half, u32 ox, u32 oy, u8 c[4])
{
	if (!half)
	{
		memcpy(c, c_grid[oy * c_gw + ox], 4);
		return;
	}
	const u8 *a = c_grid[oy * 2 * c_gw + ox * 2], *b = a + 4, *d = c_grid[(oy * 2 + 1) * c_gw + ox * 2], *e = d + 4;
	for (u32 i = 0; i < 4; i++)
		c[i] = (u8)((a[i] + b[i] + d[i] + e[i]) >> 2);
}

//pixel i of a texture block (row major in the block) , color c (y in r)
static void blk_px(u32 tf, u8* blk, u32 i, const u8 c[4])
{
	u32 x = c[0];
	switch (tf)
	{
	case 0:
		blk[i >> 1] |= (u8)((x >> 4) << ((i & 1) ? 0 : 4));
		break;
	case 1:
		blk[i] = (u8)x;
		break;
	case 2:
		blk[i] = (u8)((c[3] & 0xF0) | x >> 4);
		break;
	case 7:
		blk[i] = c[3];
		break;
	case 6:
		blk[i * 2] = c[3];
		blk[i * 2 + 1] = c[0];
		blk[32 + i * 2] = c[1];
		blk[32 + i * 2 + 1] = c[2];
		break;
	default: {
		u32 v;
		if (tf == 3)
			v = (u32)c[3] << 8 | x;
		else if (tf == 4)
			v = (u32)(c[0] >> 3) << 11 | (u32)(c[1] >> 2) << 5 | (u32)(c[2] >> 3);
		else
			v = c[3] >= 0xE0 ? 0x8000 | (u32)(c[0] >> 3) << 10 | (u32)(c[1] >> 3) << 5 | (u32)(c[2] >> 3)
			                 : (u32)(c[3] >> 5) << 12 | (u32)(c[0] >> 4) << 8 | (u32)(c[1] >> 4) << 4 | (u32)(c[2] >> 4);
		blk[i * 2] = (u8)(v >> 8);
		blk[i * 2 + 1] = (u8)v;
		break;
	}
	}
}

static void copy_tex(const gx_snap* st, u32 ctrl)
{
	const u32* bp = st->bp;
	u32 tf = (ctrl >> 4) & 7;
	bool inten = !c_z && tf <= 3 && !((ctrl >> 3) & 1);
	bool half = (ctrl >> 9) & 1;
	u32 bw, bh, bpp;
	switch (tf)
	{
	case 0:
		bw = 8, bh = 8, bpp = 4;
		break;
	case 1:
	case 2:
	case 7:
		bw = 8, bh = 4, bpp = 8;
		break;
	case 6:
		bw = 4, bh = 4, bpp = 32;
		break;
	default:
		bw = 4, bh = 4, bpp = 16;
		break;
	}
	u32 dst = (bp[BP_COPY_DST] << 5) & GX_PA_MASK;
	u32 stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = (u32)(c_x1 - c_x0 + 1), h = (u32)(c_y1 - c_y0 + 1);
	u32 ow = half ? (w + 1) >> 1 : w, oh = half ? (h + 1) >> 1 : h;
	u32 nbx = (ow + bw - 1) / bw, nby = (oh + bh - 1) / bh;
	u32 bsz = bpp == 32 ? 64 : 32;
	//the grid : whole blocks (x 2 w/ the box filter)
	c_gw = nbx * bw << half;
	c_gh = nby * bh << half;
	w = w < c_gw ? w : c_gw;
	h = h < c_gh ? h : c_gh;
	c_sw = (s32)w;
	if (!sw_generic)
		dec_start(c_x0, c_x0 + (s32)w - 1);
	for (u32 y = 0; y < h; y++)
		tex_row(inten, y, w, &c_grid[y * c_gw]);
	ring_walk(w, h, c_odd);
	//the rows in ram (it stops at the first one outside) , written in 16 pixel wide strips , each top to bottom : a
	//stride narrower than a row leaves the last strip's bytes
	u32 nr = 0, ns = bw < 16 ? 16 / bw : 1;
	while (nr < nby && gx_ram_ok(dst + nr * stride, nbx * bsz))
		nr++;
	for (u32 sx = 0; sx < nbx; sx += ns)
		for (u32 by = 0; by < nr; by++)
			for (u32 bx = sx; bx < sx + ns && bx < nbx; bx++)
			{
				u8 blk[64];
				memset(blk, 0, sizeof(blk));
				for (u32 py = 0; py < bh; py++)
					for (u32 px = 0; px < bw; px++)
					{
						u8 c[4];
						tex_px(half, bx * bw + px, by * bh + py, c);
						blk_px(tf, blk, py * bw + px, c);
					}
				u32 pa = dst + by * stride + bx * bsz;
				for (u32 i = 0; i < bsz; i++)
					g_w8(pa + i, blk[i]);
			}
	for (u32 by = 0; by < nr; by++)
	{
		tex_ram_written(dst + by * stride, nbx * bsz);
		gmem_dirty(dst + by * stride, nbx * bsz);
	}
}

//the z test of the clear (BP_ZMODE , sw_pe.cpp's)
static INLINE bool clr_ztest(u32 f, u32 z, u32 o)
{
	switch (f)
	{
	case 0:
		return false;
	case 1:
		return z < o;
	case 2:
		return z == o;
	case 3:
		return z <= o;
	case 4:
		return z > o;
	case 5:
		return z != o;
	case 6:
		return z >= o;
	default:
		return true;
	}
}

static void copy_clear(const gx_snap* st)
{
	const u32* bp = st->bp;
	u8 c[4] = { (u8)bp[BP_CLEAR_AR], (u8)(bp[BP_CLEAR_GB] >> 8), (u8)bp[BP_CLEAR_GB], (u8)(bp[BP_CLEAR_AR] >> 8) };
	u32 fmt = sw_fmt(st);
	u32 cv = sw_efb_enc(fmt, c);
	u32 bm = bp[BP_BLEND];
	u32 cm = fmt == SW_PF_RGBA6 ? 0xFFFFC0 : fmt == SW_PF_RGB565 ? 0xFFFF
	                                                             : 0xFFFFFF;
	u32 am = fmt == SW_PF_RGBA6 ? 0x3F : 0;
	u32 wm = (((bm >> 3) & 1) ? cm : 0) | (((bm >> 4) & 1) ? am : 0);
	//the z : w/ the test and update bits , where it passes
	u32 zm = bp[BP_ZMODE], zfn = (zm >> 1) & 7;
	bool zw = (zm & 1) && ((zm >> 4) & 1);
	bool f2 = fmt == SW_PF_RGB565;
	u32 zv = f2 ? gx_zcomp((bp[BP_PE_CTRL] >> 3) & 7, bp[BP_CLEAR_Z]) : bp[BP_CLEAR_Z] & 0xFFFFFF;
	//from x & ~1 , ((w - 1) | 3) + 1 wide , odd h / odd y : sw_clear_row
	s32 x0 = c_x0 & ~1, x1 = x0 + ((c_x1 - c_x0) | 3), h = c_y1 - c_y0 + 1;
	bool cb = (bp[BP_COPY] >> 1) & 1;
	x1 = x1 < SW_EFB_W - 1 ? x1 : SW_EFB_W - 1;
	s32 ye = c_y1 + (h & 1);
	if (f2)
	{
		//line pairs : the even line's old samples -> both
		for (s32 y = c_y0 & ~1; y <= ye && y < GX_F2_H; y += 2)
		{
			u32 r0 = y >= c_y0 ? sw_clear_row(y - c_y0, (u32)h, cb, false) : 0, r1 = sw_clear_row(y + 1 - c_y0, (u32)h, cb, false);
			if (y + 1 > ye)
				r1 = 0;
			if (!r0 && !r1)
				continue;
			for (s32 x = x0; x <= x1; x++)
			{
				bool w0 = r0 == 1 || (r0 > 1 && (u32)((x - x0) >> 1 & 1) == r0 - 2);
				bool w1 = r1 == 1 || (r1 > 1 && (u32)((x - x0) >> 1 & 1) == r1 - 2);
				if (!w0 && !w1)
					continue;
				u32 sc[3], sz[3];
				u32 *ec = sw_efb + gx_f2_idx((u32)x, (u32)y), *ez = SW_EFB_Z + gx_f2_idx((u32)x, (u32)y);
				gx_f2_get(ec, sc);
				gx_f2_get(ez, sz);
				for (u32 k = 0; k < 3; k++)
				{
					sc[k] = (sc[k] & ~wm) | (cv & wm);
					if (zw && clr_ztest(zfn, zv, sz[k]))
						sz[k] = zv;
				}
				for (u32 l = 0; l < 2; l++)
					if (l ? w1 : w0)
					{
						gx_f2_set(sw_efb + gx_f2_idx((u32)x, (u32)(y + (s32)l)), sc);
						gx_f2_set(SW_EFB_Z + gx_f2_idx((u32)x, (u32)(y + (s32)l)), sz);
					}
			}
		}
		return;
	}
	//odd y : from the row above (h 2 , the bottom clamp) to the one below
	s32 oy = c_y0 & 1;
	for (s32 y = c_y0 - oy; y <= c_y1 + ((h & 1) | oy) && y < SW_EFB_H; y++)
	{
		u32 rc = sw_clear_row(y - c_y0, (u32)h, cb, oy != 0);
		if (!rc)
			continue;
		for (s32 x = x0; x <= x1; x++)
		{
			if (rc > 1 && (u32)((x - x0) >> 1 & 1) != rc - 2)
				continue;
			u32 i = (u32)(y * SW_EFB_W + x);
			sw_efb[i] = (sw_efb[i] & ~wm) | (cv & wm);
			if (zw && clr_ztest(zfn, zv, SW_EFB_Z[i]))
				SW_EFB_Z[i] = zv;
		}
	}
}

void sw_copy(const gx_snap* st)
{
	u32 ctrl = st->bp[BP_COPY];
	copy_setup(st, ctrl);
	//odd x : read from x & ~1
	s32 x0 = c_x0, x1 = c_x1;
	c_x0 &= ~1;
	c_x1 = c_x0 + (x1 - x0);
	if ((ctrl >> 14) & 1)
		copy_xfb(st, ctrl);
	else
		copy_tex(st, ctrl);
	c_x0 = x0;
	c_x1 = x1;
	if ((ctrl >> 11) & 1)
		copy_clear(st);
}
