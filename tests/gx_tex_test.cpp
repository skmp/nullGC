//gx textures (tex/) : every format vs hw-tests/tools/gx_tex_ref.py (crc table) , hand checked texels ,
//tmem preload (plain , rgba8 split) and tlut loads (direct and through the fifo) , sampling : nearest/linear ,
//clamp/repeat/mirror , lod (edge/diagonal , bias , min/max clamp) , mip nearest/linear , cache semantics
//(stale until invalidated , efb copy writes too , tlut reloads) , the rules measured on a wii (r3 tex : tlut lines ,
//tlut format 3 , preload nibble order , ram mip chains) w/ vectors from the frozen rules held out on the captures
#include "unit.h"
#include "gx_util.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/tex/tex.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/host/video_out.h"
#include "gc/mem/gmem.h"

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define TEX 0x00500000
#define TLUT 0x00600000
#define TLUT_OFS 0x40//tmem 0x88000

//the table from gx_tex_ref.py : format , width , height , tlut format , crc32 of the r g b a texels
struct dec_case
{
	u32 fmt, w, h, tf, crc;
};
static const dec_case cases[] = {
	{ 0x0, 8, 8, 0, 0xCE89E818 },
	{ 0x0, 16, 16, 0, 0x4CD524AE },
	{ 0x0, 13, 7, 0, 0x8EEC3D43 },
	{ 0x1, 8, 4, 0, 0x9F353B8D },
	{ 0x1, 24, 12, 0, 0xC866B036 },
	{ 0x1, 5, 3, 0, 0xAC99F8B8 },
	{ 0x2, 16, 8, 0, 0x82A276C8 },
	{ 0x2, 11, 9, 0, 0x669BAFA0 },
	{ 0x3, 8, 8, 0, 0x30DDA328 },
	{ 0x3, 7, 5, 0, 0xDB1DFA75 },
	{ 0x4, 16, 16, 0, 0x85120D5E },
	{ 0x4, 6, 10, 0, 0x5EEEFA8C },
	{ 0x5, 16, 16, 0, 0x4FE2AA11 },
	{ 0x5, 9, 9, 0, 0xA0054F24 },
	{ 0x6, 8, 8, 0, 0x9897C682 },
	{ 0x6, 10, 6, 0, 0x04944BE4 },
	{ 0x8, 16, 16, 0, 0xA33AEE0F },
	{ 0x8, 16, 16, 1, 0x1A1D2A04 },
	{ 0x8, 9, 11, 2, 0x9D689F2E },
	{ 0x9, 16, 8, 0, 0x5CE2CFEC },
	{ 0x9, 16, 8, 1, 0x89360B8B },
	{ 0x9, 12, 5, 2, 0x47E55294 },
	{ 0xA, 8, 8, 0, 0x995F2489 },
	{ 0xA, 8, 8, 1, 0x6E3252D4 },
	{ 0xA, 6, 7, 2, 0x60FE8C10 },
	{ 0xE, 8, 8, 0, 0xD0B21EEC },
	{ 0xE, 16, 16, 0, 0x17B0C6E3 },
	{ 0xE, 12, 20, 0, 0xA76D48C5 },
	{ 0xE, 32, 8, 0, 0x40AA42A0 },
};

//xorshift32 byte stream , as the python's
static void fill(u32 pa, u32 seed, u32 n)
{
	u32 x = seed;
	for (u32 i = 0; i < n; i++)
	{
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		g_w8(pa + i, (u8)x);
	}
}

static gx_snap snap;

static void tlut_load(u32 pa, u32 ofs, u32 bytes)
{
	snap.bp[BP_TLUT_ADDR] = pa >> 5;
	snap.bp[BP_TLUT_LOAD] = ofs | ((bytes + 31) / 32) << 10;
	tex_tlut_load(&snap);
}

static void t_decode()
{
	static u8 out[32 * 32 * 4];
	for (u32 n = 0; n < sizeof(cases) / sizeof(cases[0]); n++)
	{
		const dec_case* c = &cases[n];
		fill(TEX, 0x1234567 + n, tex_level_bytes(c->fmt, c->w, c->h));
		u32 ne = c->fmt == TF_CI4 ? 16 : c->fmt == TF_CI8      ? 256
		                                 : c->fmt == TF_CI14X2 ? 16384
		                                                       : 0;
		if (ne)
		{
			fill(TLUT, 0x7654321 + n, ne * 2);
			tlut_load(TLUT, TLUT_OFS, ne * 2);
		}
		tex_decode_rgba(c->fmt, TEX, c->w, c->h, c->tf, TEX_TLUT_BASE + (TLUT_OFS << 9), out);
		u32 crc = vo_crc32(0, out, c->w * c->h * 4);
		if (crc != c->crc)
		{
			fails++;
			printf("FAIL gx_tex decode case %u (fmt %X %ux%u tlut %u) crc 0x%08X want 0x%08X (gx_tex_ref.py --dump %u)\n", n, c->fmt, c->w, c->h, c->tf, crc, c->crc, n);
		}
	}
}

static u32 px(const u8* o, u32 i)
{
	return (u32)o[i * 4] << 24 | o[i * 4 + 1] << 16 | o[i * 4 + 2] << 8 | o[i * 4 + 3];
}

//texels worked out by hand from the format descriptions
static void t_hand()
{
	u8 o[8 * 8 * 4];
	//i4 : left texel in the high nibble , i -> r g b a
	g_fill(TEX, 0, 32);
	g_w8(TEX, 0x1F);
	tex_decode_rgba(TF_I4, TEX, 8, 8, 0, 0, o);
	CHECK_EQ(px(o, 0), 0x11111111);
	CHECK_EQ(px(o, 1), 0xFFFFFFFF);
	CHECK_EQ(px(o, 2), 0);
	//ia4 : alpha high nibble
	g_w8(TEX, 0x3C);
	tex_decode_rgba(TF_IA4, TEX, 8, 4, 0, 0, o);
	CHECK_EQ(px(o, 0), 0xCCCCCC33);
	//ia8 : alpha high byte
	g_w16(TEX, 0x80C0);
	tex_decode_rgba(TF_IA8, TEX, 4, 4, 0, 0, o);
	CHECK_EQ(px(o, 0), 0xC0C0C080);
	//rgb565 : 0xF81F = 31 , 0 , 31
	g_w16(TEX, 0xF81F);
	g_w16(TEX + 2, 0x07E0);
	g_w16(TEX + 8, 0x8410);//row 1 : 16 , 32 , 16 -> 0x84 , 0x82 , 0x84
	tex_decode_rgba(TF_RGB565, TEX, 4, 4, 0, 0, o);
	CHECK_EQ(px(o, 0), 0xFF00FFFF);
	CHECK_EQ(px(o, 1), 0x00FF00FF);
	CHECK_EQ(px(o, 4), 0x848284FF);
	//rgb5a3 : bit 15 rgb555 , else a3 r4 g4 b4 (a 3 -> 0x6D)
	g_w16(TEX, 0xFC00);
	g_w16(TEX + 2, 0x3ABC);
	g_w16(TEX + 4, 0x7F00);
	tex_decode_rgba(TF_RGB5A3, TEX, 4, 4, 0, 0, o);
	CHECK_EQ(px(o, 0), 0xFF0000FF);
	CHECK_EQ(px(o, 1), 0xAABBCC6D);
	CHECK_EQ(px(o, 2), 0xFF0000FF);
	//rgba8 : 16 a r pairs , then 16 g b pairs
	g_fill(TEX, 0, 64);
	g_w16(TEX + 2, 0x8011);//texel 1 : a 0x80 r 0x11
	g_w16(TEX + 32 + 2, 0x2233);//g 0x22 b 0x33
	tex_decode_rgba(TF_RGBA8, TEX, 4, 4, 0, 0, o);
	CHECK_EQ(px(o, 1), 0x11223380);
	CHECK_EQ(px(o, 0), 0);
	//ci8 w/ an rgb565 palette
	g_w16(TLUT + 2 * 5, 0xF800);
	tlut_load(TLUT, 0, 32);
	g_w8(TEX + 1, 5);
	tex_decode_rgba(TF_CI8, TEX, 8, 4, TL_RGB565, TEX_TLUT_BASE, o);
	CHECK_EQ(px(o, 1), 0xFF0000FF);
	//cmpr : 4 color sub block (red > blue) , indices 0 1 2 3 on row 0 , then a 3 color one (index 3 transparent , rgb the average)
	g_fill(TEX, 0, 32);
	g_w32(TEX, 0xF800001F);
	g_w8(TEX + 4, 0x1B);
	g_w32(TEX + 8, 0x001FF800);//tr sub block
	g_w8(TEX + 12, 0x1B);
	tex_decode_rgba(TF_CMPR, TEX, 8, 8, 0, 0, o);
	CHECK_EQ(px(o, 0), 0xFF0000FF);
	CHECK_EQ(px(o, 1), 0x0000FFFF);
	//5/8 3/8 mixes : 255 * 5 >> 3 = 159 , 255 * 3 >> 3 = 95
	CHECK_EQ(px(o, 2), 0x9F005FFF);
	CHECK_EQ(px(o, 3), 0x5F009FFF);
	CHECK_EQ(px(o, 4), 0x0000FFFF);
	CHECK_EQ(px(o, 5), 0xFF0000FF);
	CHECK_EQ(px(o, 6), 0x7F007FFF);
	CHECK_EQ(px(o, 7), 0x7F007F00);//the average , transparent
	CHECK_EQ(px(o, 8), 0xFF0000FF);//row 1 : indices 0
	//out of ram : zeros
	o[0] = 1;
	tex_decode_rgba(TF_I8, 0x01FFFFE0, 8, 4, 0, 0, o);
	CHECK_EQ(px(o, 0), 0);
}

//sampling , map 0
static tex_ctx* ctx;
static u32 mode0, mode1;

static void map0(u32 fmt, u32 w, u32 h, u32 i1 = 0, u32 i2 = 0)
{
	snap.bp[BP_TX_MODE0] = mode0;
	snap.bp[BP_TX_MODE1] = mode1;
	snap.bp[BP_TX_IMAGE0] = (w - 1) | (h - 1) << 10 | fmt << 20;
	snap.bp[BP_TX_IMAGE1] = i1;
	snap.bp[BP_TX_IMAGE2] = i2;
	snap.bp[BP_TX_IMAGE3] = TEX >> 5;
	snap.seq++;
	tex_setup(ctx, &snap);
}

#define T(x) ((s32)((x) * (1 << GX_TC_FRAC)))

//quad at (s , t) , x derivative (dsx , dtx) , y (dsy , dty) , pixel 0's texel
static u32 quad(s32 s, s32 t, s32 dsx = 0, s32 dtx = 0, s32 dsy = 0, s32 dty = 0)
{
	s32 st[4][2] = { { s, t }, { s + dsx, t + dtx }, { s + dsy, t + dty }, { s + dsx + dsy, t + dtx + dty } };
	u8 o[4][4];
	tex_sample(ctx, 0, st, 1, o);
	return px(o[0], 0);
}

//4x4 rgba8 , texel (x , y) = 10+40x , 20+40y , x+4y , 255-x-4y
static u32 tx(u32 x, u32 y)
{
	return (10 + 40 * x) << 24 | (20 + 40 * y) << 16 | (x + 4 * y) << 8 | (255 - x - 4 * y);
}
static void grid()
{
	for (u32 i = 0; i < 16; i++)
	{
		u32 v = tx(i & 3, i >> 2);
		g_w16(TEX + i * 2, (u16)((v & 255) << 8 | v >> 24));
		g_w16(TEX + 32 + i * 2, (u16)(v >> 8));
	}
	tex_invalidate(&snap);
}

//repeat / mirror on sizes not a power of 2 , nearest : what a wii read (pin/tex wrap2 , texel coordinate i -> x) . the
//size - 1 field masks the index : repeat i & (n - 1) , mirror (i & n ? ~i : i) & (n - 1)
static const struct
{
	u32 n, mode;
	s32 i;
	u32 x;
} wrap_np2[] = {
	{ 5, 1, 3780, 4 },
	{ 10, 2, 35336, 1 },
	{ 13, 1, -1407, 0 },
	{ 13, 2, 524, 0 },
	{ 20, 2, -13546, 1 },
	{ 30, 1, -2159, 17 },
	{ 30, 2, 621, 16 },
	{ 36, 1, -59263, 1 },
	{ 36, 2, 18259, 3 },
	{ 63, 1, -12839, 24 },
	{ 65, 1, 1186, 0 },
	{ 65, 2, 508, 0 },
	{ 96, 2, -1183, 30 },
	{ 100, 1, -1709, 67 },
	{ 100, 2, 1858, 33 },
	{ 127, 1, -13322, 118 },
	{ 129, 1, 1902, 0 },
	{ 200, 1, 2801, 193 },
	{ 257, 2, -2103, 0 },
	{ 533, 1, 884, 532 },
	{ 533, 2, -431, 4 },
	{ 700, 2, -5529, 152 },
	{ 713, 2, -197, 192 },
	{ 726, 1, -958, 64 },
	{ 726, 2, 1427, 580 },
	{ 768, 1, -50121, 55 },
	{ 768, 2, -17386, 22 },
	{ 947, 1, -2388, 672 },
	{ 1000, 1, 10957, 709 },
};

static void t_wrap_np2()
{
	for (auto& v : wrap_np2)
	{
		//n x 1 rgba8 , texel x : r g = x
		g_fill(TEX, 0, (v.n + 3) / 4 * 64);
		for (u32 x = 0; x < v.n; x++)
		{
			g_w8(TEX + (x >> 2) * 64 + (x & 3) * 2, 255);
			g_w8(TEX + (x >> 2) * 64 + (x & 3) * 2 + 1, (u8)x);
			g_w8(TEX + (x >> 2) * 64 + 32 + (x & 3) * 2, (u8)(x >> 8));
		}
		tex_invalidate(&snap);
		mode0 = v.mode;
		mode1 = 0;
		map0(TF_RGBA8, v.n, 1);
		u32 c = quad(T(v.i) + T(0.5), T(0.5));
		CHECK_EQ((c >> 24) | ((c >> 16) & 255) << 8, v.x);
	}
}

static void t_wrap_filter()
{
	grid();
	//nearest , clamp
	mode0 = 0;
	mode1 = 0;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(1.5), T(2.5)), tx(1, 2));
	CHECK_EQ(quad(T(1.99), T(0)), tx(1, 0));
	CHECK_EQ(quad(T(-0.5), T(9)), tx(0, 3));
	CHECK_EQ(quad(T(4.5), T(-7)), tx(3, 0));
	//repeat s , mirror t
	mode0 = 1 | 2 << 2;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(4.5), T(0.5)), tx(0, 0));
	CHECK_EQ(quad(T(-0.5), T(4.5)), tx(3, 3));
	CHECK_EQ(quad(T(-4.5), T(5.5)), tx(3, 2));
	CHECK_EQ(quad(T(9.5), T(-0.5)), tx(1, 0));
	CHECK_EQ(quad(T(0.5), T(-1.5)), tx(0, 1));
	CHECK_EQ(quad(T(0.5), T(8.5)), tx(0, 0));
	CHECK_EQ(quad(T(0.5), T(7.5)), tx(0, 0));
	//mirror s : period 8 , 4..7 -> 3..0
	mode0 = 2;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(4.5), T(0.5)), tx(3, 0));
	CHECK_EQ(quad(T(6.5), T(0.5)), tx(1, 0));
	CHECK_EQ(quad(T(8.5), T(0.5)), tx(0, 0));
	//linear mag (bit 4) , between 4 texel centers : s then t averaged , each truncated (b : 0 1 4 5 -> 0 4 -> 2 , a :
	//255 254 251 250 -> 254 250 -> 252)
	mode0 = 1 << 4;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(1), T(1)), 30u << 24 | 40 << 16 | 2 << 8 | 252);
	CHECK_EQ(quad(T(1.5), T(2.5)), tx(1, 2));
	//clamp at the edge : texel 0 only
	CHECK_EQ(quad(T(0.25), T(0.5)), tx(0, 0));
	//repeat : 1/4 of texel 3 , 3/4 of texel 0
	mode0 = 1 << 4 | 1;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(0.25), T(0.5)), 40u << 24 | 20 << 16 | 0 << 8 | 254);
	//3/4 of the way in t : row 1 * 3/4 + row 2 / 4 , g 60*3/4+100/4 = 70
	mode0 = 1 << 4;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(0.5), T(1.75)), 10u << 24 | 70 << 16 | 5 << 8 | 250);
	//no mips : a minified quad still reads level 0 , linear min filter (bit 7)
	mode0 = 4 << 5;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(1), T(1), T(3)), 30u << 24 | 40 << 16 | 2 << 8 | 252);
	//min nearest , mag linear : the lod decides
	mode0 = 1 << 4;
	map0(TF_RGBA8, 4, 4);
	CHECK_EQ(quad(T(1), T(1), T(2)), tx(1, 1));
	CHECK_EQ(quad(T(1), T(1), T(1)), tx(1, 1));//lod 0 : min
	CHECK_EQ(quad(T(1), T(1), T(1) - 1), 30u << 24 | 40 << 16 | 2 << 8 | 252);
}

//8x8 rgba8 , 4 levels , level l solid , + one 1x1 block after them (what a wii reads as level 4)
static const u32 lev_c[5] = { 0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF, 0x80402010 };
static void mips()
{
	u32 o = 0, w = 8;
	for (u32 l = 0; l < 5; l++, w >>= 1)
	{
		u32 n = tex_level_bytes(TF_RGBA8, w ? w : 1, w ? w : 1);
		u32 v = lev_c[l];
		for (u32 b = 0; b < n; b += 64)
			for (u32 i = 0; i < 16; i++)
			{
				g_w16(TEX + o + b + i * 2, (u16)((v & 255) << 8 | v >> 24));
				g_w16(TEX + o + b + 32 + i * 2, (u16)(v >> 8));
			}
		o += n;
	}
	tex_invalidate(&snap);
}

#define MIN(f) ((f) << 5)
#define BIAS(b) (((b) & 0xFF) << 9)
#define LOD(lo, hi) ((lo) | (hi) << 8)

static void t_lod()
{
	mips();
	//nearest mip (1) , max lod 10
	mode0 = MIN(1);
	mode1 = LOD(0, 160);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(1)), lev_c[0]);
	CHECK_EQ(quad(0, 0, T(2)), lev_c[1]);
	CHECK_EQ(quad(0, 0, 0, 0, 0, T(2)), lev_c[1]);//y derivative
	CHECK_EQ(quad(0, 0, T(2.8)), lev_c[1]);//lod 1.49
	CHECK_EQ(quad(0, 0, T(3)), lev_c[2]);//lod 1.58
	CHECK_EQ(quad(0, 0, T(4)), lev_c[2]);
	CHECK_EQ(quad(0, 0, T(8)), lev_c[3]);
	//past the 1x1 level (3) : 1x1 levels , after it up to level max(3 + 1 , 3) , then at the base (pin/tex mip)
	CHECK_EQ(quad(0, 0, T(16)), lev_c[4]);
	CHECK_EQ(quad(0, 0, T(32)), lev_c[0]);
	CHECK_EQ(quad(0, 0, T(64)), lev_c[0]);
	CHECK_EQ(quad(0, 0, T(0.25)), lev_c[0]);
	//lod bias +1 / -1 (s2.5)
	mode0 = MIN(1) | BIAS(32);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(2)), lev_c[2]);
	mode0 = MIN(1) | BIAS(-32);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(2)), lev_c[0]);
	CHECK_EQ(quad(0, 0, T(4)), lev_c[1]);
	//max lod 1 , min lod 2
	mode0 = MIN(1);
	mode1 = LOD(0, 16);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(8)), lev_c[1]);
	mode1 = LOD(32, 160);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(1)), lev_c[2]);
	//mip on , max lod 0 : only level 0
	mode1 = LOD(0, 0);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(8)), lev_c[0]);
	//linear mip (2) : lod 1.5 (x derivative 3) , half of levels 1 and 2 , truncated ; (2 , 2) is lod 1
	mode0 = MIN(2);
	mode1 = LOD(0, 160);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(3)), 0x007F7FFF);
	CHECK_EQ(quad(0, 0, T(2), T(2)), lev_c[1]);
	CHECK_EQ(quad(0, 0, T(2)), lev_c[1]);
	CHECK_EQ(quad(0, 0, T(8)), lev_c[3]);
	CHECK_EQ(quad(0, 0, T(16)), lev_c[4]);
	//lod 3.5 : half of level 3 and the block after it
	CHECK_EQ(quad(0, 0, T(12)), 0xBF9F8F87u);
	//lin mip lin (6) , same
	mode0 = MIN(6);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(T(3), T(3), T(3)), 0x007F7FFF);
	//an odd bias (1/32) : x derivative 340/128 , lod 1/32ths : (8 - 7) 32 + floor(340 32 / 256) - 32 + 1 = 43 , level 1 *
	//21/32 + level 2 * 11/32
	mode0 = MIN(2) | BIAS(1);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, 340), 0x00A757FF);
	//diagonal lod (bit 8) : p1-p0 (4 , 0) , p2-p0 (-4 , 0) , the diagonals 0 and 8 long -> lod 3 ; edge
	//lod : rho 4 -> 2
	mode0 = MIN(1);
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(4), 0, T(-4), 0), lev_c[2]);
	mode0 = MIN(1) | 1 << 8;
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, T(4), 0, T(-4), 0), lev_c[3]);
	CHECK_EQ(quad(0, 0, T(2), 0, 0, T(2)), lev_c[1]);//square quad : same as edge (|-2| is a step under 2 , the other diagonal 2)
	//field mode (bp 0x68 bit 0 , a wii) : the y difference halved , x not ; bit 1 nothing
	mode0 = MIN(1);
	snap.bp[BP_FIELD_MODE] = 1;
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, 0, 0, 0, T(4)), lev_c[1]);
	CHECK_EQ(quad(0, 0, T(4)), lev_c[2]);
	snap.bp[BP_FIELD_MODE] = 2;
	map0(TF_RGBA8, 8, 8);
	CHECK_EQ(quad(0, 0, 0, 0, 0, T(4)), lev_c[2]);
	snap.bp[BP_FIELD_MODE] = 0;
}

static void t_tmem()
{
	//plain preload (type 2 : ram order) : 2 lines to even 0x10000 , the map reads tmem (IMAGE1 bit 21)
	fill(TEX, 77, 64);
	snap.bp[BP_PRELOAD_ADDR] = TEX >> 5;
	snap.bp[BP_PRELOAD_EVEN] = 0x10000 >> 5;
	snap.bp[BP_PRELOAD_ODD] = 0x90000 >> 5;
	snap.bp[BP_PRELOAD] = 2 | 2 << 15;
	tex_preload(&snap);
	CHECK_EQ(tex_tmem[0x10000 / 4], g_r32(TEX));
	CHECK_EQ(tex_tmem[0x10000 / 4 + 15], g_r32(TEX + 60));
	CHECK_EQ(tex_tmem[0x10000 / 4 + 16], 0);
	u8 want[8 * 4 * 4], o[4][4];
	tex_decode_rgba(TF_RGB565, TEX, 8, 4, 0, 0, want);
	mode0 = 0;
	mode1 = 0;
	map0(TF_RGB565, 8, 4, 0x10000 >> 5 | 1 << 21);
	g_fill(TEX, 0, 64);//ram changes , tmem doesn't
	s32 st[4][2] = { { T(5.5), T(2.5) }, { T(6.5), T(2.5) }, { T(5.5), T(3.5) }, { T(6.5), T(3.5) } };
	tex_sample(ctx, 0, st, 15, o);
	CHECK_EQ(px(o[0], 0), px(want, 2 * 8 + 5));
	CHECK_EQ(px(o[3], 0), px(want, 3 * 8 + 6));
	//rgba8 preload (type 3) : 64 byte ram blocks split , ar 32 to even , gb 32 to odd
	fill(TEX, 99, 128);
	snap.bp[BP_PRELOAD] = 2 | 3 << 15;
	tex_preload(&snap);
	CHECK_EQ(tex_tmem[0x10000 / 4], g_r32(TEX));
	CHECK_EQ(tex_tmem[0x10000 / 4 + 8], g_r32(TEX + 64));
	CHECK_EQ(tex_tmem[0x90000 / 4], g_r32(TEX + 32));
	CHECK_EQ(tex_tmem[0x90000 / 4 + 15], g_r32(TEX + 124));
	u8 w8[8 * 4 * 4];
	tex_decode_rgba(TF_RGBA8, TEX, 8, 4, 0, 0, w8);
	map0(TF_RGBA8, 8, 4, 0x10000 >> 5 | 1 << 21, 0x90000 >> 5);
	tex_sample(ctx, 0, st, 15, o);
	CHECK_EQ(px(o[0], 0), px(w8, 2 * 8 + 5));
	CHECK_EQ(px(o[1], 0), px(w8, 2 * 8 + 6));
	CHECK_EQ(px(o[3], 0), px(w8, 3 * 8 + 6));
	//preloaded mips (non rgba8) alternate banks : 8x4 i8 level 0 at even , 4x2 level 1 at odd
	g_fill(TEX, 0x40, 32);
	snap.bp[BP_PRELOAD] = 1;
	tex_preload(&snap);
	g_fill(TEX, 0xC0, 32);
	snap.bp[BP_PRELOAD_EVEN] = 0x90000 >> 5;
	tex_preload(&snap);
	mode0 = MIN(1);
	mode1 = LOD(0, 16);
	map0(TF_I8, 8, 4, 0x10000 >> 5 | 1 << 21, 0x90000 >> 5);
	CHECK_EQ(quad(0, 0, T(1)), 0x40404040);
	CHECK_EQ(quad(0, 0, T(2)), 0xC0C0C0C0);
	//a whole rgba8 mip chain in one type 3 preload (7 blocks) : every level keeps the ar/gb split
	mips();
	snap.bp[BP_PRELOAD_EVEN] = 0x10000 >> 5;
	snap.bp[BP_PRELOAD] = 7 | 3 << 15;
	tex_preload(&snap);
	g_fill(TEX, 0, 64 * 7);
	mode1 = LOD(0, 48);
	map0(TF_RGBA8, 8, 8, 0x10000 >> 5 | 1 << 21, 0x90000 >> 5);
	CHECK_EQ(quad(0, 0, T(1)), lev_c[0]);
	CHECK_EQ(quad(0, 0, T(2)), lev_c[1]);
	CHECK_EQ(quad(0, 0, T(4)), lev_c[2]);
	CHECK_EQ(quad(0, 0, T(8)), lev_c[3]);
	//tlut load : entry e at 32 byte line ofs * 16 + e of the odd half , 16 times
	fill(TLUT, 5, 96);
	tlut_load(TLUT, 3, 96);
	CHECK_EQ(tex_tmem[(0x80000 + (3 << 9)) / 4], (g_r32(TLUT) >> 16) * 0x10001);
	CHECK_EQ(tex_tmem[(0x80000 + (3 << 9)) / 4 + 7], (g_r32(TLUT) >> 16) * 0x10001);
	CHECK_EQ(tex_tmem[(0x80000 + (3 << 9) + 47 * 32) / 4], (g_r32(TLUT + 92) & 0xFFFF) * 0x10001);
}

static void t_cache()
{
	mode0 = 0;
	mode1 = 0;
	g_fill(TEX, 0x11, 32);
	tex_invalidate(&snap);
	map0(TF_I8, 8, 4);
	CHECK_EQ(quad(T(1), T(1)), 0x11111111);
	//cpu write : stale until invalidated
	g_fill(TEX, 0x22, 32);
	CHECK_EQ(quad(T(1), T(1)), 0x11111111);
	map0(TF_I8, 8, 4);//reloading the regs doesn't invalidate
	CHECK_EQ(quad(T(1), T(1)), 0x11111111);
	tex_invalidate(&snap);
	CHECK_EQ(quad(T(1), T(1)), 0x22222222);
	//gx writes (efb copy) : stale too when the texture fits its map's cache regions (a wii keeps the cached texels ,
	//r3 tex 92 , 32 kb regions) , else dropped (no regions here : IMAGE1/2 bits 15-17 0)
	map0(TF_I8, 8, 4, 3 << 15, 3 << 15);
	CHECK_EQ(quad(T(1), T(1)), 0x22222222);
	g_fill(TEX, 0x33, 32);
	tex_ram_written(TEX, 32);
	CHECK_EQ(quad(T(1), T(1)), 0x22222222);
	tex_invalidate(&snap);
	CHECK_EQ(quad(T(1), T(1)), 0x33333333);
	map0(TF_I8, 8, 4);
	CHECK_EQ(quad(T(1), T(1)), 0x33333333);
	g_fill(TEX, 0x44, 32);
	tex_ram_written(TEX + 31, 1);
	CHECK_EQ(quad(T(1), T(1)), 0x44444444);
	//a tlut load changes ci textures w/o an invalidate
	g_fill(TEX, 0x01, 32);
	g_w16(TLUT, 0x00FF);
	g_w16(TLUT + 2, 0x80FF);
	tlut_load(TLUT, 0, 32);
	tex_invalidate(&snap);
	snap.bp[BP_TX_TLUT] = 0 | TL_IA8 << 10;
	map0(TF_CI8, 8, 4);
	CHECK_EQ(quad(T(1), T(1)), 0xFFFFFF80);
	g_w16(TLUT + 2, 0x4010);
	tlut_load(TLUT, 0, 32);
	CHECK_EQ(quad(T(1), T(1)), 0x10101040);
	//another palette (tlut reg) w/o a load
	g_w16(TLUT + 2, 0x2020);
	tlut_load(TLUT, 1, 32);
	snap.bp[BP_TX_TLUT] = 1 | TL_IA8 << 10;
	map0(TF_CI8, 8, 4);
	CHECK_EQ(quad(T(1), T(1)), 0x20202020);
	snap.bp[BP_TX_TLUT] = 0;
}

//tlut lines (r3 tex 81 82 , rule_tl_v1 / rule_tf3_v1 , 0 wrong on 3 held out seeds)
static void t_tlut()
{
	u8 o[8 * 8 * 4];
	tex_reset();
	for (u32 i = 0; i < 64; i++)
		g_w16(TLUT + i * 2, (u16)(0x1000 + i));
	//32 entries from line 0x3FF0 : 0x3FF0-0x3FFF , then 0-0x0F
	snap.bp[BP_TLUT_ADDR] = TLUT >> 5;
	snap.bp[BP_TLUT_LOAD] = 0x3FF | 2 << 10;
	tex_tlut_load(&snap);
	CHECK_EQ(tex_tmem[(0x80000 + 0x3FF3 * 32) / 4 + 5], 0x10031003);
	CHECK_EQ(tex_tmem[(0x80000 + 0x0001 * 32) / 4], 0x10111011);
	//count 0x401 : ((n - 1) & 0x3FF) + 1 = 1 line ; count 0 : nothing
	snap.bp[BP_TLUT_ADDR] = (TLUT + 64) >> 5;
	snap.bp[BP_TLUT_LOAD] = 5 | 0x401 << 10;
	tex_tlut_load(&snap);
	snap.bp[BP_TLUT_LOAD] = 6 | 0 << 10;
	tex_tlut_load(&snap);
	CHECK_EQ(tex_tmem[(0x80000 + 0x5F * 32) / 4], 0x102F102F);
	CHECK_EQ(tex_tmem[(0x80000 + 0x60 * 32) / 4], 0);
	//lookups : line (r << 4 | idx) & 0x3FFF , or-ed : r 0x3FF idx 0x13 -> 0x3FF3 (entry 3 , not 0x13 as added)
	g_fill(TEX, 0, 32);
	g_w8(TEX, 0x13);
	g_w8(TEX + 1, 0x0F);
	tex_decode_rgba(TF_CI8, TEX, 8, 4, TL_IA8, TEX_TLUT_BASE + (0x3FF << 9), o);
	CHECK_EQ(px(o, 0), 0x03030310);
	CHECK_EQ(px(o, 1), 0x0F0F0F10);
	//ci14x2 : 14 bits , r 5 | 0x0F
	g_w16(TEX, 0xC00F);
	tex_decode_rgba(TF_CI14X2, TEX, 4, 4, TL_IA8, TEX_TLUT_BASE + (5 << 9), o);
	CHECK_EQ(px(o, 0), 0x2F2F2F10);
	//tlut format 3 : entry 0xABCD read by texel parity , ci4 nibble (x & 1) * 2 + (y & 1) from the top as I4 , ci8 byte
	//x & 1 as I8 , ci14x2 that byte as IA4
	g_w16(TLUT, 0xABCD);
	tlut_load(TLUT, 0x20, 32);
	g_fill(TEX, 0, 32);
	tex_decode_rgba(TF_CI4, TEX, 8, 8, TL_PART, TEX_TLUT_BASE + (0x20 << 9), o);
	CHECK_EQ(px(o, 0), 0xAAAAAAAA);
	CHECK_EQ(px(o, 8), 0xBBBBBBBB);
	CHECK_EQ(px(o, 1), 0xCCCCCCCC);
	CHECK_EQ(px(o, 9), 0xDDDDDDDD);
	tex_decode_rgba(TF_CI8, TEX, 8, 4, TL_PART, TEX_TLUT_BASE + (0x20 << 9), o);
	CHECK_EQ(px(o, 8), 0xABABABAB);
	CHECK_EQ(px(o, 9), 0xCDCDCDCD);
	tex_decode_rgba(TF_CI14X2, TEX, 4, 4, TL_PART, TEX_TLUT_BASE + (0x20 << 9), o);
	CHECK_EQ(px(o, 0), 0xBBBBBBAA);
	CHECK_EQ(px(o, 1), 0xDDDDDDCC);
	//a line a preload wrote (16 different words) : the word (x & 1) * 3 + (y & 1) * 12 (seen after a cache fill wrote
	//the line , 16 px , not held out)
	for (u32 i = 0; i < 16; i++)
		g_w16(TEX + 64 + i * 2, (u16)(0x2000 + i));
	snap.bp[BP_PRELOAD_ADDR] = (TEX + 64) >> 5;
	snap.bp[BP_PRELOAD_EVEN] = (0x80000 + 0x200 * 32) >> 5;
	snap.bp[BP_PRELOAD] = 1 | 2 << 15;
	tex_preload(&snap);
	g_w32(TEX, 0);
	tex_decode_rgba(TF_CI8, TEX, 8, 4, TL_IA8, TEX_TLUT_BASE + (0x20 << 9), o);
	CHECK_EQ(px(o, 0), 0x00000020);
	CHECK_EQ(px(o, 1), 0x03030320);
	CHECK_EQ(px(o, 8), 0x0C0C0C20);
	CHECK_EQ(px(o, 9), 0x0F0F0F20);
}

//preload nibble order (r3 tex 88 , rule_pre_v1 , 0 wrong on 2 held out seeds) : ram line byte i = i * 37 + 11 , preloaded
//w/ type 0-3 , the 64 I4 texels and the 32 I8 ones of an 8x8 / 8x4 map (one block)
static const char* pre_i4[4] = { "0335577ab0385ad2588aaccfb0385ad29ccee013f47c9e16e1133568f47c9e16",
                                 "0b30557a9fc4e90e33587da2c7ec11365b80a5caef14395e83a8cdf2173c6186",
                                 "03579ce0b05af49e357ace1338d27c1658ace135b05af49e8acf136838d27c16",
                                 "03579ce0b05af49e357ace1338d27c1658ace135b05af49e8acf136838d27c16" };
static const char* pre_i8[4] = { "0b303358557a7da25b8083a8a5cacdf29fc4c7ece90e1136ef14173c395e6186",
                                 "09bf3c045e5970ae3c375e8c71d1a3265ebf8104a359c5ae8137a38cc6d1f826",
                                 "0b30557a9fc4e90e33587da2c7ec11365b80a5caef14395e83a8cdf2173c6186",
                                 "0b30557a9fc4e90e33587da2c7ec11365b80a5caef14395e83a8cdf2173c6186" };

static u32 hexn(const char* s, u32 i)
{
	u32 c = (u8)s[i];
	return c <= '9' ? c - '0' : c - 'a' + 10;
}

static void t_pre()
{
	for (u32 i = 0; i < 64; i++)
		g_w8(TEX + i, (u8)(i * 37 + 11));
	mode0 = 0;
	mode1 = 0;
	for (u32 t = 0; t < 4; t++)
	{
		snap.bp[BP_PRELOAD_ADDR] = TEX >> 5;
		snap.bp[BP_PRELOAD_EVEN] = 0x30000 >> 5;
		snap.bp[BP_PRELOAD_ODD] = 0xB0000 >> 5;
		snap.bp[BP_PRELOAD] = 1 | t << 15;
		tex_preload(&snap);
		map0(TF_I4, 8, 8, 0x30000 >> 5 | 1 << 21, 0xB0000 >> 5);
		for (u32 i = 0; i < 64; i++)
		{
			u32 v = hexn(pre_i4[t], i) * 17;
			if (quad(T((i & 7) + 0.5), T((i >> 3) + 0.5)) != v * 0x01010101)
			{
				fails++;
				printf("FAIL gx_tex preload type %u i4 texel %u : 0x%08X want 0x%02X\n", t, i, quad(T((i & 7) + 0.5), T((i >> 3) + 0.5)), v);
				break;
			}
		}
		map0(TF_I8, 8, 4, 0x30000 >> 5 | 1 << 21, 0xB0000 >> 5);
		for (u32 i = 0; i < 32; i++)
		{
			u32 v = hexn(pre_i8[t], i * 2) << 4 | hexn(pre_i8[t], i * 2 + 1);
			if (quad(T((i & 7) + 0.5), T((i >> 3) + 0.5)) != v * 0x01010101)
			{
				fails++;
				printf("FAIL gx_tex preload type %u i8 texel %u : 0x%08X want 0x%02X\n", t, i, quad(T((i & 7) + 0.5), T((i >> 3) + 0.5)), v);
				break;
			}
		}
	}
}

//ram mip chains (r3 tex 99 , rule_mip_v2 , 0 wrong on held out mpf 3) : format , w , h , level -> its size , row pitch
//(blocks) , first block from the base
struct mip_case
{
	u32 fmt, w, h, l, lw, lh, pitch, blk;
};
static const mip_case mip_cases[] = {
	{ 4, 12, 40, 1, 6, 20, 1, 2 },
	{ 4, 12, 40, 2, 3, 10, 1, 3 },
	{ 4, 100, 7, 1, 50, 4, 12, 2 },
	{ 4, 100, 7, 3, 13, 1, 3, 4 },
	{ 0, 33, 17, 1, 17, 9, 2, 1 },
	{ 0, 33, 17, 2, 9, 5, 1, 2 },
	{ 1, 96, 40, 3, 12, 5, 1, 11 },
	{ 1, 96, 40, 5, 3, 2, 1, 13 },
	{ 2, 80, 80, 4, 5, 5, 1, 12 },
	{ 3, 48, 48, 4, 3, 3, 1, 22 },
	{ 5, 40, 96, 5, 2, 3, 1, 24 },
	{ 6, 13, 17, 1, 7, 9, 2, 4 },
	{ 6, 13, 17, 4, 1, 2, 1, 8 },
	{ 0, 64, 64, 7, 1, 1, 1, 0 },
	{ 6, 128, 3, 6, 2, 1, 1, 63 },
	{ 1, 5, 129, 8, 1, 1, 1, 0 },
};

static void t_mip()
{
	for (const mip_case& c : mip_cases)
	{
		tex_lvl v;
		tex_lvl_get(c.fmt, c.w, c.h, c.l, false, &v);
		if (v.w != c.lw || v.h != c.lh || v.pitch != c.pitch || v.blk != c.blk)
		{
			fails++;
			printf("FAIL gx_tex mip fmt %u %ux%u level %u : %ux%u pitch %u block %u , want %ux%u %u %u\n", c.fmt, c.w, c.h, c.l, v.w, v.h, v.pitch, v.blk, c.lw,
			       c.lh, c.pitch, c.blk);
		}
	}
	//sampled : rgb565 12x40 , level 1 (6x20 , 1 block a row , from block 2) , block k solid k * 0x0841 : texel (5 , 0) is
	//in block 2 + 0 * 1 + 1 , (2 , 5) in 2 + 1 * 1 + 0
	for (u32 k = 0; k < 64; k++)
		for (u32 i = 0; i < 16; i++)
			g_w16(TEX + k * 32 + i * 2, (u16)(k * 0x0841));
	tex_invalidate(&snap);
	mode0 = MIN(1);
	mode1 = LOD(16, 16);
	map0(TF_RGB565, 12, 40);
	u8 o[4];
	{
		u8 w3[16 * 4], w4[16 * 4];
		tex_decode_rgba(TF_RGB565, TEX + 3 * 32, 4, 4, 0, 0, w3);
		tex_decode_rgba(TF_RGB565, TEX + 4 * 32, 4, 4, 0, 0, w4);
		memcpy(o, w3, 4);
		CHECK_EQ(quad(T(10.5), T(0.5), T(2)), px(o, 0));
		memcpy(o, w3, 4);
		CHECK_EQ(quad(T(4.5), T(10.5), T(2)), px(o, 0));
		memcpy(o, w4, 4);
		CHECK_EQ(quad(T(4.5), T(18.5), T(2)), px(o, 0));
	}
	mode0 = 0;
	mode1 = 0;
}

//the bp ops through the fifo (cp -> backend op -> tex)
static void t_fifo()
{
	gxt_mode(true);
	fill(TLUT, 31, 64);
	fill(TEX, 32, 64);
	gxt_bp(BP_TLUT_ADDR, TLUT >> 5);
	gxt_bp(BP_TLUT_LOAD, 0x100 | 2 << 10);
	gxt_bp(BP_PRELOAD_ADDR, TEX >> 5);
	gxt_bp(BP_PRELOAD_EVEN, 0x20000 >> 5);
	gxt_bp(BP_PRELOAD_ODD, 0);
	gxt_bp(BP_PRELOAD, 2 | 2 << 15);
	gxt_bp(BP_TEX_INVAL, 0x1000);
	gxt_flush();
	CHECK_EQ(tex_tmem[(0x80000 + (0x100 << 9)) / 4], (g_r32(TLUT) >> 16) * 0x10001);
	CHECK_EQ(tex_tmem[(0x80000 + (0x100 << 9) + 31 * 32) / 4 + 7], (g_r32(TLUT + 60) & 0xFFFF) * 0x10001);
	CHECK_EQ(tex_tmem[0x20000 / 4], g_r32(TEX));
	CHECK_EQ(tex_tmem[0x20000 / 4 + 15], g_r32(TEX + 60));
	//gc_reset clears tmem
	gxt_mode(true);
	CHECK_EQ(tex_tmem[0x20000 / 4], 0);
}

static int gx_tex_tests()
{
	fails = 0;
	gxt_mode(true);
	memset(&snap, 0, sizeof(snap));
	ctx = tex_create();
	t_decode();
	t_hand();
	t_wrap_filter();
	t_wrap_np2();
	t_lod();
	t_tmem();
	t_cache();
	t_tlut();
	t_pre();
	t_mip();
	tex_destroy(ctx);
	t_fifo();
	return fails;
}

UNIT_TEST(gx_tex, gx_tex_tests);
