//gx sw renderer , efb copies + cpu peek/poke : xfb (yuyv , y scale , gamma , vertical filter , clamp) ,
//texture copies in every copy format (block tiling , intensity , z source , 2x box downscale) , clear on
//copy (update masks) , peek/poke format conversion + pe alpha read modes , copy sequences a wii made (the ring ,
//odd x , field modes)
//expected values worked out by hand (but the wii's copies) : bt.601 studio range rgb -> ycbcr (white 235/128/128 , red 82/90/240 ,
//blue 41/240/110) , the gx texture block layouts (public texture format descriptions , yagcd)
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gc_context.h"
#include "gc/mem/mem.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include <math.h>
#include <vector>

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define DST 0x00500000

static gx_snap S;
static u32 seqc = 0x50000000;

static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq = ++seqc;
}

static void st_default()
{
	memset(&S, 0, sizeof(S));
	bp(BP_BLEND, 0x18);
	bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
	bp(BP_COPY_FILTER1, 21);
	memset(sw_efb, 0, SW_EFB_PIX * 8);
	g_fill(DST, 0xEE, 0x10000);
}

static void put(u32 x, u32 y, u32 rgb)
{
	sw_efb[y * SW_EFB_W + x] = rgb;
}

//copy src rect , dst , stride bytes , control
static void copy(u32 x, u32 y, u32 w, u32 h, u32 stride, u32 ctrl)
{
	bp(BP_COPY_SRC, x | y << 10);
	bp(BP_COPY_SIZE, (w - 1) | (h - 1) << 10);
	bp(BP_COPY_DST, DST >> 5);
	bp(BP_COPY_STRIDE, stride >> 5);
	bp(BP_COPY, ctrl);
	gx_be_sw.op(&S, BP_COPY);
}

#define XFB (1 << 14)

static void t_xfb()
{
	st_default();
	//16 wide : rows white , black , red , red/blue pairs
	for (u32 x = 0; x < 16; x++)
	{
		put(x, 0, 0xFFFFFF);
		put(x, 1, 0x000000);
		put(x, 2, 0xFF0000);
		put(x, 3, x & 1 ? 0x0000FF : 0xFF0000);
	}
	copy(0, 0, 16, 4, 32, XFB);
	CHECK_EQ(g_r32(DST), 0xEB80EB80);
	CHECK_EQ(g_r32(DST + 28), 0xEB80EB80);
	CHECK_EQ(g_r32(DST + 32), 0x10801080);
	CHECK_EQ(g_r32(DST + 64), 0x525A52F0);
	//pair red , blue : y 82 , 41 , u (240 + 2 * 90 + 240) >> 2 = 165 , v (110 + 2 * 240 + 110) >> 2 = 175 ; the first
	//pair has no pixel to the left , its red again : u (3 * 90 + 240) >> 2 = 127 , v 207
	CHECK_EQ(g_r32(DST + 96), 0x527F29CF);
	CHECK_EQ(g_r32(DST + 100), 0x52A529AF);
	CHECK_EQ(g_r32(DST + 124), 0x52A529AF);
	//nothing past the 4 lines
	CHECK_EQ(g_r32(DST + 128), 0xEEEEEEEE);
	//y scale 256/128 : 7 lines , the odd ones half way : (235 + 16) / 2 -> 126 , y (82 + 82) / 2 , u (90 + 127) / 2 -> 109 ,
	//v (240 + 207) / 2 -> 224
	g_fill(DST, 0xEE, 0x400);
	bp(BP_COPY_YSCALE, 128);
	copy(0, 0, 16, 4, 32, XFB | 1 << 10);
	CHECK_EQ(g_r32(DST + 0 * 32), 0xEB80EB80);
	CHECK_EQ(g_r32(DST + 1 * 32), 0x7E807E80);
	CHECK_EQ(g_r32(DST + 2 * 32), 0x10801080);
	CHECK_EQ(g_r32(DST + 4 * 32), 0x525A52F0);
	CHECK_EQ(g_r32(DST + 5 * 32), 0x526D3EE0);
	CHECK_EQ(g_r32(DST + 6 * 32), 0x527F29CF);
	CHECK_EQ(g_r32(DST + 7 * 32), 0xEEEEEEEE);
	//y scale bit clear : the reg is ignored
	g_fill(DST, 0xEE, 0x400);
	copy(0, 0, 16, 4, 32, XFB);
	CHECK_EQ(g_r32(DST + 4 * 32), 0xEEEEEEEE);
	//gamma 2.2 : gray 128 -> round (255 (128 / 255) ^ (1 / 2.2)) , y = (220 g + 4224) >> 8
	st_default();
	for (u32 x = 0; x < 16; x++)
		put(x, 0, 0x808080);
	copy(0, 0, 16, 1, 32, XFB | 2 << 7);
	u32 g = (u32)floor(255 * pow(128 / 255.0, 1 / 2.2) + 0.5);
	u32 yv = (220 * g + 4224) >> 8;
	CHECK_EQ(g_r32(DST), yv << 24 | 0x80 << 16 | yv << 8 | 0x80);
	//3 is 2.2 too
	copy(0, 0, 16, 1, 32, XFB | 3 << 7);
	CHECK_EQ(g_r32(DST), yv << 24 | 0x80 << 16 | yv << 8 | 0x80);
	copy(0, 0, 16, 1, 32, XFB | 1 << 7);
	g = (u32)floor(255 * pow(128 / 255.0, 1 / 1.7) + 0.5);
	yv = (220 * g + 4224) >> 8;
	CHECK_EQ(g_r32(DST), yv << 24 | 0x80 << 16 | yv << 8 | 0x80);
	//deflicker filter 8 8 10 12 10 8 8 : prev 16/64 , this 32/64 , next 16/64 ; rows white black white
	st_default();
	for (u32 x = 0; x < 16; x++)
	{
		put(x, 10, 0xFFFFFF);
		put(x, 11, 0);
		put(x, 12, 0xFFFFFF);
		put(x, 9, 0);
	}
	bp(BP_COPY_FILTER0, 8 | 8 << 6 | 10 << 12 | 12 << 18);
	bp(BP_COPY_FILTER1, 10 | 8 << 6 | 8 << 12);
	//clamped at the rect : the top line's prev is itself (255 * 48 >> 6 = 191) , the middle 255 * 32 >> 6 = 127
	copy(0, 10, 16, 3, 32, XFB | 3);
	u32 y191 = (220 * 191 + 4224) >> 8, y127 = (220 * 127 + 4224) >> 8;
	CHECK_EQ(g_r32(DST) >> 24, y191);
	CHECK_EQ(g_r32(DST + 32) >> 24, y127);
	CHECK_EQ(g_r32(DST + 64) >> 24, y191);
	//not clamped : the top line's prev is efb line 9 (black) , 255 * 32 >> 6 = 127
	copy(0, 10, 16, 3, 32, XFB);
	CHECK_EQ(g_r32(DST) >> 24, y127);
	//the sum wraps at 512 before the limit : white , weights 63 63 63 : 255 * 189 >> 6 = 753 & 511 = 241 ; 100 ,
	//same : 295 -> 255
	bp(BP_COPY_FILTER0, 63 << 12 | 63 << 18);
	bp(BP_COPY_FILTER1, 63);
	for (u32 x = 0; x < 16; x++)
		put(x, 11, 0x646464);
	copy(0, 10, 16, 2, 32, XFB | 3);
	CHECK_EQ(g_r32(DST) >> 24, (220 * 241 + 4224) >> 8);
	CHECK_EQ(g_r32(DST + 32) >> 24, 0xEB);
	//rgba6 source : 6 bit channels widened , 63 -> 255
	st_default();
	for (u32 x = 0; x < 16; x++)
		put(x, 0, 0xFFFFFF);
	bp(BP_PE_CTRL, SW_PF_RGBA6);
	copy(0, 0, 16, 1, 32, XFB);
	CHECK_EQ(g_r32(DST), 0xEB80EB80);
}

static void t_clear()
{
	st_default();
	for (u32 y = 0; y < 8; y++)
		for (u32 x = 0; x < 8; x++)
		{
			put(x, y, 0x123456);
			SW_EFB_Z[y * SW_EFB_W + x] = 0x111111;
		}
	bp(BP_CLEAR_AR, 0x40 << 8 | 0xAA);
	bp(BP_CLEAR_GB, 0xBB << 8 | 0xCC);
	bp(BP_CLEAR_Z, 0xABCDEF);
	bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
	copy(2, 2, 4, 4, 32, XFB | 1 << 11);
	CHECK_EQ(sw_efb[2 * SW_EFB_W + 2], 0xAABBCC);
	CHECK_EQ(sw_efb[5 * SW_EFB_W + 5], 0xAABBCC);
	CHECK_EQ(sw_efb[6 * SW_EFB_W + 5], 0x123456);
	CHECK_EQ(sw_efb[5 * SW_EFB_W + 1], 0x123456);
	CHECK_EQ(SW_EFB_Z[3 * SW_EFB_W + 3], 0xABCDEF);
	CHECK_EQ(SW_EFB_Z[3 * SW_EFB_W + 6], 0x111111);
	//the copy read the old contents
	CHECK_EQ(g_r32(DST) >> 24, (66 * 0x12 + 129 * 0x34 + 25 * 0x56 + 4224) >> 8);
	//the clear z passes the z test like a draw ; z off w/ the update bit : no z write (r4 zclr0 on a wii) , the color
	//ignores the test
	static const u32 zms[][2] = { { 0 << 1 | 1 << 4, 0 }, { 1 | 1 << 1 | 1 << 4, 0 }, { 1 | 4 << 1 | 1 << 4, 1 }, { 1 | 4 << 1, 0 } };
	for (auto& zm : zms)
	{
		SW_EFB_Z[3 * SW_EFB_W + 3] = 0x111111;
		sw_efb[3 * SW_EFB_W + 3] = 0;
		bp(BP_ZMODE, zm[0]);
		copy(2, 2, 4, 4, 32, XFB | 1 << 11);
		CHECK_EQ(SW_EFB_Z[3 * SW_EFB_W + 3], zm[1] ? 0xABCDEF : 0x111111);
		CHECK_EQ(sw_efb[3 * SW_EFB_W + 3], 0xAABBCC);
	}
	//the width goes up to a multiple of 4 , from the rect's left : 34 wide at 188 clears 188 - 223 , an even height doesn't
	for (u32 i = 0; i < 3; i++)
	{
		st_default();
		bp(BP_CLEAR_AR, 0xAA);
		bp(BP_CLEAR_GB, 0xBB << 8 | 0xCC);
		bp(BP_CLEAR_Z, 0xABCDEF);
		bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
		u32 x0 = i ? 190 : 188;
		copy(x0, 2, 34, 2, 320, i == 2 ? 1 << 4 | 1 << 9 | 1 << 11 : XFB | 1 << 11);
		for (u32 x = x0 - 4; x < x0 + 44; x++)
		{
			bool in = x >= x0 && x < x0 + 36;
			CHECK_EQ(sw_efb[3 * SW_EFB_W + x], in ? 0xAABBCC : 0);
			CHECK_EQ(SW_EFB_Z[3 * SW_EFB_W + x], in ? 0xABCDEF : 0);
			CHECK_EQ(sw_efb[4 * SW_EFB_W + x], 0);
		}
		//not past the efb
		copy(638, 2, 2, 2, 320, XFB | 1 << 11);
		CHECK_EQ(sw_efb[3 * SW_EFB_W + 639], 0xAABBCC);
		CHECK_EQ(sw_efb[4 * SW_EFB_W], 0);
	}
	//no z update , no color update : only alpha (rgba6)
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGBA6);
	put(0, 0, 0x123456);
	SW_EFB_Z[0] = 0x111111;
	bp(BP_CLEAR_AR, 0x40 << 8 | 0xAA);
	bp(BP_CLEAR_Z, 0xABCDEF);
	bp(BP_BLEND, 0x10);
	copy(0, 0, 2, 2, 32, XFB | 1 << 11);
	CHECK_EQ(sw_efb[0], (0x123456u & ~0x3Fu) | 0x10);
	CHECK_EQ(SW_EFB_Z[0], 0x111111);
	//the clear's shape , clears of the pin/copy r2 hold-out (rgb exact on a wii) : from x & ~1 ; an odd h clears every
	//other pixel pair in the last 1 or 2 (bottom clamp) quad rows of its last 16 row tile , the last row below the rect .
	//the pixels cleared and rows h - 3 .. h at x & ~1 .. + 7 (bit i : pixel i)
	struct
	{
		u32 x, y, w, h, cb, n;
		u8 row[4];
	} cl[] = {
		{ 463, 360, 29, 50, 1, 1600, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_0 p0f1
		{ 580, 460, 38, 22, 0, 880, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_0 p0f1
		{ 98, 348, 49, 8, 0, 416, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_0 p0f1
		{ 198, 368, 11, 9, 1, 96, { 0x33, 0x33, 0x33, 0x33 } },//hr2_9102_0 p0f1
		{ 30, 338, 79, 45, 1, 3520, { 0x33, 0x33, 0x33, 0x33 } },//hr2_9102_0 p0f1
		{ 75, 174, 227, 7, 0, 1596, { 0xFF, 0xFF, 0x33, 0x33 } },//hr2_9102_0 p0f1
		{ 114, 286, 85, 8, 1, 704, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_0 p0f1
		{ 295, 288, 222, 3, 1, 448, { 0xCC, 0xCC, 0xCC, 0xCC } },//hr2_9102_0 p0f1
		{ 260, 238, 39, 3, 0, 120, { 0xFF, 0xFF, 0x33, 0x33 } },//hr2_9102_0 p0f1
		{ 533, 182, 67, 28, 0, 1904, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_0 p0f1
		{ 557, 342, 39, 23, 1, 880, { 0xCC, 0xCC, 0xCC, 0xCC } },//hr2_9102_0 p0f2
		{ 398, 400, 80, 28, 1, 2240, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_1 p1f1
		{ 151, 28, 7, 4, 1, 32, { 0xFF, 0xFF, 0xFF, 0x00 } },//hr2_9102_1 p1f1
		{ 54, 302, 12, 45, 0, 540, { 0xFF, 0xFF, 0xCC, 0xCC } },//hr2_9102_1 p1f1
		{ 379, 74, 59, 37, 0, 2220, { 0xFF, 0xFF, 0xCC, 0xCC } },//hr2_9102_2 p2f2
	};
	for (auto& c : cl)
	{
		st_default();
		bp(BP_CLEAR_AR, 0xAA);
		bp(BP_CLEAR_GB, 0xBB << 8 | 0xCC);
		bp(BP_CLEAR_Z, 0xABCDEF);
		bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
		copy(c.x, c.y, c.w, c.h, 1280, XFB | c.cb << 1 | 1 << 11);
		u32 n = 0, nz = 0, x0 = c.x & ~1u;
		for (u32 y = c.y - 2; y < c.y + c.h + 3 && y < SW_EFB_H; y++)
			for (u32 x = x0 > 8 ? x0 - 8 : 0; x < x0 + c.w + 12 && x < SW_EFB_W; x++)
			{
				n += sw_efb[y * SW_EFB_W + x] == 0xAABBCC;
				nz += SW_EFB_Z[y * SW_EFB_W + x] == 0xABCDEF;
			}
		CHECK_EQ(n, c.n);
		CHECK_EQ(nz, c.n);
		for (u32 r = 0; r < 4; r++)
		{
			u32 m = 0;
			for (u32 i = 0; i < 8; i++)
				m |= (u32)(sw_efb[(c.y + c.h - 3 + r) * SW_EFB_W + x0 + i] == 0xAABBCC) << i;
			CHECK_EQ(m, c.row[r]);
		}
	}
}

//texel byte offset of (x , y) in a w wide texture , block bw x bh of bsz bytes , bits per texel bpp
static u32 tofs(u32 x, u32 y, u32 w, u32 bw, u32 bh, u32 bsz, u32 bpp)
{
	u32 nbx = (w + bw - 1) / bw;
	u32 blk = (y / bh) * nbx + x / bw;
	u32 i = (y % bh) * bw + x % bw;
	return blk * bsz + i * bpp / 8;
}

//tf : bits 4-6 , + 8 : bit 3 , r instead of y (z : the format's high bit)
static u32 tctrl(u32 tf, u32 b15 = 0, u32 half = 0)
{
	return (tf & 7) << 4 | (tf >> 3) << 3 | b15 << 15 | half << 9;
}

//efb 16x16 : r = 16x + y , g = 255 - 8y , b = x * 9 , alpha (rgba6) = (x + y) & 63 ; z = x << 16 | y << 8 | 7
static void tpattern(u32 fmt)
{
	for (u32 y = 0; y < 16; y++)
		for (u32 x = 0; x < 16; x++)
		{
			u8 c[4] = { (u8)(16 * x + y), (u8)(255 - 8 * y), (u8)(x * 9), (u8)(((x + y) & 63) << 2) };
			sw_efb[y * SW_EFB_W + x] = sw_efb_enc(fmt, c);
			SW_EFB_Z[y * SW_EFB_W + x] = x << 16 | y << 8 | 7;
		}
}

static void t_tex()
{
	const u32 W = 16, H = 16;
	st_default();
	tpattern(SW_PF_RGB8);
	//rgba8 : 4x4 blocks of 64 bytes , a r pairs then g b pairs , 4 blocks a row = 256 byte stride
	copy(0, 0, W, H, 256, tctrl(6));
	{
		//the block , then the texel's 2 bytes in the a r half (+32 : the g b half)
		u32 x = 5, y = 6, o = (y / 4) * 256 + (x / 4) * 64;
		u32 i = (y % 4) * 4 + x % 4;
		CHECK_EQ(g_r8(DST + o + i * 2), 255);
		CHECK_EQ(g_r8(DST + o + i * 2 + 1), 16 * x + y);
		CHECK_EQ(g_r8(DST + o + 32 + i * 2), 255 - 8 * y);
		CHECK_EQ(g_r8(DST + o + 32 + i * 2 + 1), x * 9);
	}
	//rgb565 , 4x4 blocks of 32 bytes , 128 byte stride
	copy(0, 0, W, H, 128, tctrl(4));
	{
		u32 x = 9, y = 13, o = tofs(x, y, W, 4, 4, 32, 16);
		u32 r = 16 * x + y, gg = 255 - 8 * y, b = x * 9;
		CHECK_EQ(g_r16(DST + o), (r >> 3) << 11 | (gg >> 2) << 5 | b >> 3);
	}
	//rgb5a3 : rgb8 alpha 255 -> the 555 form
	copy(0, 0, W, H, 128, tctrl(5));
	{
		u32 x = 3, y = 2, o = tofs(x, y, W, 4, 4, 32, 16);
		u32 r = 16 * x + y, gg = 255 - 8 * y, b = x * 9;
		CHECK_EQ(g_r16(DST + o), 0x8000 | (r >> 3) << 10 | (gg >> 3) << 5 | b >> 3);
	}
	//i8 , 8x4 blocks , 2 a row = 64 byte stride ; bits 15 , 16 do nothing
	for (u32 k = 0; k < 4; k++)
	{
		g_fill(DST, 0xEE, 0x200);
		copy(0, 0, W, H, 64, tctrl(1) | k << 15);
		u32 x = 11, y = 7, o = tofs(x, y, W, 8, 4, 32, 8);
		u32 r = 16 * x + y, gg = 255 - 8 * y, b = x * 9;
		CHECK_EQ(g_r8(DST + o), (66 * r + 129 * gg + 25 * b + 4224) >> 8);
	}
	//r8 : the same format number , bit 3
	copy(0, 0, W, H, 64, tctrl(9));
	CHECK_EQ(g_r8(DST + tofs(11, 7, W, 8, 4, 32, 8)), 16 * 11 + 7);
	//r4 : 8x8 blocks , first texel in the high nibble
	copy(0, 0, W, H, 64, tctrl(8));
	{
		u32 o = tofs(6, 9, W, 8, 8, 32, 4);
		CHECK_EQ(g_r8(DST + o), ((16 * 6 + 9) >> 4) << 4 | (16 * 7 + 9) >> 4);
	}
	//a8 , bit 3 only matters to the i formats
	copy(0, 0, W, H, 64, tctrl(7));
	CHECK_EQ(g_r8(DST + tofs(2, 3, W, 8, 4, 32, 8)), 255);
	copy(0, 0, W, H, 64, tctrl(15));
	CHECK_EQ(g_r8(DST + tofs(2, 3, W, 8, 4, 32, 8)), 255);
	copy(0, 0, W, H, 128, tctrl(12));
	CHECK_EQ(g_r16(DST + tofs(2, 3, W, 4, 4, 32, 16)), (35 >> 3) << 11 | ((255 - 24) >> 2) << 5 | 18 >> 3);
	//ra4 , ra8 (the alpha first)
	copy(0, 0, W, H, 64, tctrl(10));
	CHECK_EQ(g_r8(DST + tofs(2, 3, W, 8, 4, 32, 8)), 0xF0 | 35 >> 4);
	copy(0, 0, W, H, 128, tctrl(11));
	CHECK_EQ(g_r16(DST + tofs(2, 3, W, 4, 4, 32, 16)), 255 << 8 | 35);
	//gamma before the format : 2.2 of red
	copy(0, 0, W, H, 64, tctrl(9) | 2 << 7);
	CHECK_EQ(g_r8(DST + tofs(2, 3, W, 8, 4, 32, 8)), (u32)floor(255 * pow(35 / 255.0, 1 / 2.2) + 0.5));
	//rgba6 source : ia4 , ia8 w/ intensity , a from the efb
	st_default();
	tpattern(SW_PF_RGBA6);
	bp(BP_PE_CTRL, SW_PF_RGBA6);
	copy(0, 0, W, H, 128, tctrl(3, 1));
	{
		u8 c[4];
		sw_efb_dec(SW_PF_RGBA6, sw_efb[3 * SW_EFB_W + 2], c);
		u32 yv = (66 * c[0] + 129 * c[1] + 25 * c[2] + 4224) >> 8;
		CHECK_EQ(c[3], 20);
		CHECK_EQ(g_r16(DST + tofs(2, 3, W, 4, 4, 32, 16)), (u32)c[3] << 8 | yv);
		copy(0, 0, W, H, 64, tctrl(2, 1));
		CHECK_EQ(g_r8(DST + tofs(2, 3, W, 8, 4, 32, 8)), (c[3] & 0xF0) | yv >> 4);
		//rgb5a3 translucent : a3 r4 g4 b4
		copy(0, 0, W, H, 128, tctrl(5));
		CHECK_EQ(g_r16(DST + tofs(2, 3, W, 4, 4, 32, 16)), (u32)(c[3] >> 5) << 12 | (u32)(c[0] >> 4) << 8 | (u32)(c[1] >> 4) << 4 | (u32)(c[2] >> 4));
	}
	//2x box downscale : 8x8 out of 16x16 , rgba8 , (2 , 1) = the mean of (4..5 , 2..3) , cut
	st_default();
	tpattern(SW_PF_RGB8);
	copy(0, 0, W, H, 128, tctrl(6, 0, 1));
	{
		u32 i = 1 * 4 + 2;
		u32 r = (16 * 4 + 2 + 16 * 5 + 2 + 16 * 4 + 3 + 16 * 5 + 3) >> 2;
		u32 gg = (2 * (255 - 16) + 2 * (255 - 24)) >> 2;
		u32 b = (2 * 36 + 2 * 45) >> 2;
		CHECK_EQ(g_r8(DST + i * 2 + 1), r);
		CHECK_EQ(g_r8(DST + 32 + i * 2), gg);
		CHECK_EQ(g_r8(DST + 32 + i * 2 + 1), b);
		//the second block of the row : 64 bytes on , then the next block row at the stride
		CHECK_EQ(g_r8(DST + 64 + 1), (16 * 8 + 16 * 9 + 16 * 8 + 1 + 16 * 9 + 1) >> 2);
		CHECK_EQ(g_r8(DST + 128 + 1), (16 * 0 + 8 + 16 * 1 + 8 + 16 * 0 + 9 + 16 * 1 + 9) >> 2);
	}
	//i8 : y per pixel , then the mean of the 4 y
	put(0, 0, 0xFF0000);
	put(1, 0, 0x0000FF);
	put(0, 1, 0x010101);
	put(1, 1, 0x020202);
	copy(0, 0, W, H, 64, tctrl(1, 0, 1));
	CHECK_EQ(g_r8(DST), (82 + 41 + 17 + 18) >> 2);
	//z source (pe format z24) : the color path on (z hi , mid , lo , 0xFF) , bit 3 of the code does nothing , no y u v
	//(r4 z16 on a wii) ; z = x << 16 | y << 8 | 7
	st_default();
	tpattern(SW_PF_RGB8);
	bp(BP_PE_CTRL, SW_PF_Z24);
	copy(0, 0, W, H, 256, tctrl(6));
	{
		u32 x = 5, y = 6, i = (y % 4) * 4 + x % 4, o = (y / 4) * 256 + (x / 4) * 64;
		CHECK_EQ(g_r8(DST + o + i * 2), 0xFF);
		CHECK_EQ(g_r8(DST + o + i * 2 + 1), x);
		CHECK_EQ(g_r8(DST + o + 32 + i * 2), y);
		CHECK_EQ(g_r8(DST + o + 32 + i * 2 + 1), 7);
	}
	//ia8 : 0xFF , z hi
	copy(0, 0, W, H, 128, tctrl(3));
	CHECK_EQ(g_r16(DST + tofs(5, 6, W, 4, 4, 32, 16)), 0xFF00 | 5);
	copy(0, 0, W, H, 128, tctrl(11));
	CHECK_EQ(g_r16(DST + tofs(5, 6, W, 4, 4, 32, 16)), 0xFF00 | 5);
	//12 : rgb565 of the 3 bytes
	copy(0, 0, W, H, 128, tctrl(12));
	CHECK_EQ(g_r16(DST + tofs(5, 6, W, 4, 4, 32, 16)), 1 << 5);
	//i8 : z hi (1 and 9) , 10 : ia4 0xF , z hi >> 4
	copy(0, 0, W, H, 64, tctrl(1));
	CHECK_EQ(g_r8(DST + tofs(5, 6, W, 8, 4, 32, 8)), 5);
	copy(0, 0, W, H, 64, tctrl(9));
	CHECK_EQ(g_r8(DST + tofs(5, 6, W, 8, 4, 32, 8)), 5);
	copy(0, 0, W, H, 64, tctrl(10));
	CHECK_EQ(g_r8(DST + tofs(5, 6, W, 8, 4, 32, 8)), 0xF0);
	copy(0, 0, W, H, 64, tctrl(1, 1));
	CHECK_EQ(g_r8(DST + tofs(5, 6, W, 8, 4, 32, 8)), 5);
	//i4 : z hi >> 4 , 0 for x < 16
	copy(0, 0, W, H, 64, tctrl(0));
	CHECK_EQ(g_r8(DST + tofs(4, 6, W, 8, 8, 32, 4)), 0);
	//14 : rgba8
	copy(0, 0, W, H, 256, tctrl(14));
	CHECK_EQ(g_r16(DST), 0xFF00);
	//the box per byte , truncating : (4 5 4 5 , 6 6 7 7 , 7) >> 2
	copy(0, 0, W, H, 128, tctrl(6, 0, 1));
	{
		u32 x = 2, y = 3, i = (y % 4) * 4 + x % 4;
		CHECK_EQ(g_r8(DST + i * 2 + 1), 4);
		CHECK_EQ(g_r8(DST + 32 + i * 2), 6);
		CHECK_EQ(g_r8(DST + 32 + i * 2 + 1), 7);
	}
	//the vertical filter : 0 0 0 0 0 0 64 (the next line) , clamped at the rect's bottom
	bp(BP_COPY_FILTER0, 0);
	bp(BP_COPY_FILTER1, 63 << 12);
	copy(0, 0, W, H, 64, tctrl(9) | 2);
	CHECK_EQ(g_r8(DST + tofs(5, 6, W, 8, 4, 32, 8)), (5 * 63) >> 6);
	bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
	bp(BP_COPY_FILTER1, 21);
}

static void t_peek()
{
	gc_context* c = gc_ctx();
	gx_bp.bp[BP_PE_CTRL] = SW_PF_RGB8;
	c->pe.cfg[4] = 0;
	WriteMem32(0xC8000000 | 5 << 2 | 7 << 12, 0x11223344);
	CHECK_EQ(sw_efb[7 * SW_EFB_W + 5], 0x223344);
	CHECK_EQ(ReadMem32(0xC8000000 | 5 << 2 | 7 << 12), 0x00223344);
	c->pe.cfg[4] = 1;
	CHECK_EQ(ReadMem32(0xC8000000 | 5 << 2 | 7 << 12), 0xFF223344);
	c->pe.cfg[4] = 2;
	CHECK_EQ(ReadMem32(0xC8000000 | 5 << 2 | 7 << 12), 0xFF223344);
	//rgba6 : truncated on poke , widened on peek
	gx_bp.bp[BP_PE_CTRL] = SW_PF_RGBA6;
	WriteMem32(0xC8000000 | 6 << 2 | 7 << 12, 0x80FF4000);
	CHECK_EQ(sw_efb[7 * SW_EFB_W + 6], 63u << 18 | 16 << 12 | 32);
	CHECK_EQ(ReadMem32(0xC8000000 | 6 << 2 | 7 << 12), 0x82FF4100);
	//rgb565 : pixel (7 , 7) , all 3 samples (gx_efb.h)
	gx_bp.bp[BP_PE_CTRL] = SW_PF_RGB565;
	WriteMem32(0xC8000000 | 7 << 2 | 7 << 12, 0x00FF8008);
	u32 s[3];
	gx_f2_get(sw_efb + gx_f2_idx(7, 7), s);
	CHECK_EQ(s[0], 31u << 11 | 32 << 5 | 1);
	CHECK_EQ(s[2], 31u << 11 | 32 << 5 | 1);
	CHECK_EQ(ReadMem32(0xC8000000 | 7 << 2 | 7 << 12), 0xFFFF8208);
	//z : 0x3F800000 | z >> 1 , raw w/ pe 0x08 bit 2 (a wii's corners)
	gx_bp.bp[BP_PE_CTRL] = SW_PF_RGB8;
	WriteMem32(0xC8400000 | 5 << 2 | 7 << 12, 0x01ABCDEF);
	CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), 0x3FD5E6F7);
	c->pe.cfg[4] = 6;
	CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), 0x00ABCDEF);
	static const u32 zk[6][2] = { { 0, 0x3F800000 }, { 1, 0x3F800000 }, { 0x7FFFFF, 0x3FBFFFFF }, { 0x800000, 0x3FC00000 }, { 0xFFFFFE, 0x3FFFFFFF }, { 0xFFFFFF, 0x3FFFFFFF } };
	for (u32 i = 0; i < 6; i++)
	{
		c->pe.cfg[4] = 0;
		WriteMem32(0xC8400000 | 5 << 2 | 7 << 12, zk[i][0]);
		CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), zk[i][1]);
		c->pe.cfg[4] = 4;
		CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), zk[i][0]);
	}
	//outside the efb : reads 0 , writes dropped
	WriteMem32(0xC8000000 | 700 << 2 | 7 << 12, 0x11223344);
	CHECK_EQ(ReadMem32(0xC8000000 | 700 << 2 | 7 << 12), 0);
	gx_bp.bp[BP_PE_CTRL] = 0;
	c->pe.cfg[4] = 0;
}

//copies a wii made (pin/copy p3 p8 p10 captures) of an efb holding the coordinate pattern (r x , g y , b x >> 8 |
//(y >> 8) << 2 | 0xA0 , rgb8) , every copy of a frame in order , fnv-1a of the bytes it wrote for the checked ones :
//the bytes outside the rect from the ring (an earlier copy's tiles , the walk strip by strip) , odd x , field modes
struct gxt_pcopy
{
	u8 frame, chk;
	u16 x, y, w, h;
	u32 ctrl, f0, f1, ys, stride, o, n, fnv;
};
static const gxt_pcopy gxt_pcopies[] = {
	{ 0, 0, 0, 0, 16, 16, 0x00063, 0x595000, 0x00015, 256, 256, 0x00000, 1024, 0x00000000 },//p3 a
	{ 0, 1, 100, 200, 2, 2, 0x00063, 0x595000, 0x00015, 256, 64, 0x00600, 64, 0x4259F225 },//p3 a
	{ 1, 0, 10, 20, 64, 64, 0x00063, 0x595000, 0x00015, 256, 1024, 0x00000, 16384, 0x00000000 },//p3 k
	{ 1, 1, 100, 200, 66, 2, 0x00063, 0x595000, 0x00015, 256, 1088, 0x04200, 1088, 0x576C1A05 },//p3 k
	{ 1, 1, 300, 300, 2, 66, 0x00063, 0x595000, 0x00015, 256, 64, 0x04840, 1088, 0x8C085D85 },//p3 k
	{ 2, 0, 41, 100, 2, 4, 0x00060, 0x595000, 0x00015, 256, 64, 0x00000, 64, 0x00000000 },//p8 ox
	{ 2, 0, 171, 100, 3, 4, 0x00060, 0x595000, 0x00015, 256, 64, 0x00240, 64, 0x00000000 },//p8 ox
	{ 2, 0, 301, 100, 4, 4, 0x00060, 0x595000, 0x00015, 256, 64, 0x00480, 64, 0x00000000 },//p8 ox
	{ 2, 0, 431, 100, 5, 4, 0x00060, 0x595000, 0x00015, 256, 128, 0x006C0, 128, 0x00000000 },//p8 ox
	{ 2, 0, 41, 140, 8, 4, 0x00060, 0x595000, 0x00015, 256, 128, 0x00940, 128, 0x00000000 },//p8 ox
	{ 2, 0, 171, 140, 15, 4, 0x00060, 0x595000, 0x00015, 256, 256, 0x00BC0, 256, 0x00000000 },//p8 ox
	{ 2, 0, 301, 140, 16, 4, 0x00060, 0x595000, 0x00015, 256, 256, 0x00EC0, 256, 0x00000000 },//p8 ox
	{ 2, 0, 431, 140, 17, 4, 0x00060, 0x595000, 0x00015, 256, 320, 0x011C0, 320, 0x00000000 },//p8 ox
	{ 2, 0, 41, 180, 18, 4, 0x00060, 0x595000, 0x00015, 256, 320, 0x01500, 320, 0x00000000 },//p8 ox
	{ 2, 0, 171, 180, 31, 4, 0x00060, 0x595000, 0x00015, 256, 512, 0x01840, 512, 0x00000000 },//p8 ox
	{ 2, 0, 301, 180, 32, 4, 0x00060, 0x595000, 0x00015, 256, 512, 0x01C40, 512, 0x00000000 },//p8 ox
	{ 2, 0, 431, 180, 33, 4, 0x00060, 0x595000, 0x00015, 256, 576, 0x02040, 576, 0x00000000 },//p8 ox
	{ 2, 0, 41, 220, 34, 4, 0x00060, 0x595000, 0x00015, 256, 576, 0x02480, 576, 0x00000000 },//p8 ox
	{ 2, 0, 171, 220, 40, 4, 0x00060, 0x595000, 0x00015, 256, 640, 0x028C0, 640, 0x00000000 },//p8 ox
	{ 2, 0, 301, 220, 47, 4, 0x00060, 0x595000, 0x00015, 256, 768, 0x02D40, 768, 0x00000000 },//p8 ox
	{ 2, 0, 431, 220, 48, 4, 0x00060, 0x595000, 0x00015, 256, 768, 0x03240, 768, 0x00000000 },//p8 ox
	{ 2, 1, 41, 260, 49, 4, 0x00060, 0x595000, 0x00015, 256, 832, 0x03740, 832, 0xAFCA81E5 },//p8 ox
	{ 2, 1, 171, 260, 63, 4, 0x00060, 0x595000, 0x00015, 256, 1024, 0x03C80, 1024, 0x47BE1655 },//p8 ox
	{ 2, 1, 301, 260, 64, 4, 0x00060, 0x595000, 0x00015, 256, 1024, 0x04280, 1024, 0x47262285 },//p8 ox
	{ 2, 1, 431, 260, 65, 4, 0x00060, 0x595000, 0x00015, 256, 1088, 0x04880, 1088, 0xCC82D555 },//p8 ox
	{ 3, 1, 100, 100, 24, 20, 0x04000, 0x595000, 0x00015, 256, 64, 0x00000, 1280, 0x5710A8C7 },//p10 xfb
	{ 3, 1, 100, 228, 24, 20, 0x04400, 0x595000, 0x00015, 128, 64, 0x00D00, 2496, 0x879B3042 },//p10 xfb
	{ 3, 1, 100, 300, 24, 20, 0x04400, 0x595000, 0x00015, 200, 64, 0x02380, 1600, 0xC62D6F64 },//p10 xfb
	{ 3, 1, 200, 100, 24, 20, 0x05000, 0x595000, 0x00015, 256, 64, 0x03300, 0, 0x811C9DC5 },//p10 xfb
	{ 3, 1, 200, 228, 24, 20, 0x05400, 0x595000, 0x00015, 128, 64, 0x04000, 0, 0x811C9DC5 },//p10 xfb
	{ 3, 1, 200, 300, 24, 20, 0x05400, 0x595000, 0x00015, 200, 64, 0x05680, 0, 0x811C9DC5 },//p10 xfb
	{ 3, 1, 300, 100, 24, 20, 0x06000, 0x595000, 0x00015, 256, 64, 0x06600, 640, 0xC872FF4B },//p10 xfb
	{ 3, 1, 300, 228, 24, 20, 0x06400, 0x595000, 0x00015, 128, 64, 0x07300, 1280, 0x8D488A21 },//p10 xfb
	{ 3, 1, 300, 300, 24, 20, 0x06400, 0x595000, 0x00015, 200, 64, 0x08980, 832, 0xA67BAFD8 },//p10 xfb
	{ 3, 1, 400, 100, 24, 20, 0x07000, 0x595000, 0x00015, 256, 64, 0x09900, 640, 0xD13B0D66 },//p10 xfb
	{ 3, 1, 400, 228, 24, 20, 0x07400, 0x595000, 0x00015, 128, 64, 0x0A600, 1216, 0xFA508D6D },//p10 xfb
	{ 3, 1, 400, 300, 24, 20, 0x07400, 0x595000, 0x00015, 200, 64, 0x0BC80, 768, 0xB0829EF3 },//p10 xfb
};

static u32 fnv(u32 pa, u32 n)
{
	u32 h = 0x811C9DC5;
	for (u32 i = 0; i < n; i++)
		h = (h ^ g_r8(pa + i)) * 0x01000193;
	return h;
}

static void t_pin()
{
	st_default();
	for (u32 y = 0; y < SW_EFB_H; y++)
		for (u32 x = 0; x < SW_EFB_W; x++)
			put(x, y, (x & 255) << 16 | (y & 255) << 8 | (x >> 8 | (y >> 8) << 2 | 0xA0));
	g_fill(DST, 0xEE, 0x10000);
	u32 fr = ~0u, nc = 0;
	for (const gxt_pcopy& c : gxt_pcopies)
	{
		if (c.frame != fr)
			g_fill(DST, 0xEE, 0x10000);
		fr = c.frame;
		bp(BP_COPY_FILTER0, c.f0);
		bp(BP_COPY_FILTER1, c.f1);
		bp(BP_COPY_YSCALE, c.ys);
		bp(BP_COPY_SRC, c.x | c.y << 10);
		bp(BP_COPY_SIZE, (c.w - 1) | (c.h - 1) << 10);
		bp(BP_COPY_DST, (DST + c.o) >> 5);
		bp(BP_COPY_STRIDE, c.stride >> 5);
		bp(BP_COPY, c.ctrl);
		gx_be_sw.op(&S, BP_COPY);
		if (!c.chk)
			continue;
		nc++;
		if (c.n)
			CHECK_EQ(fnv(DST + c.o, c.n), c.fnv);
		else//field mode 1 : nothing written
			for (u32 i = 0; i < c.stride * 40; i++)
				CHECK_EQ(g_r8(DST + c.o + i), 0xEE);
		if (&c == &gxt_pcopies[1])
		{
			//2x2 at (100 , 200) : pixel (2 , 0) of the block is the 16x16 fill copy's (2 , 0) , rgba8 a r / g b
			CHECK_EQ(g_r8(DST + c.o + 4), 0xFF);
			CHECK_EQ(g_r8(DST + c.o + 5), 0x02);
			CHECK_EQ(g_r8(DST + c.o + 36), 0x00);
			CHECK_EQ(g_r8(DST + c.o + 37), 0xA0);
		}
	}
	CHECK_EQ(nc, 19);
}

//rgb565_z16 (gc/gx/gx_efb.h , r4 z16 on a wii) : the z formats , the sample layout , the 7 tap copy filter , the
//line pair clear
static void t_f2()
{
	//z 0 0x123456 0x7FFFFF 0x800000 0xC00000 0xE12345 0xF23456 0xFFF000 0xFFFF80 0xFFFFFF in z formats 0-7
	static const u32 zin[10] = { 0, 0x123456, 0x7FFFFF, 0x800000, 0xC00000, 0xE12345, 0xF23456, 0xFFF000, 0xFFFF80, 0xFFFFFF };
	static const u16 zout[8][10] = {
		{ 0x0000, 0x1234, 0x7FFF, 0x8000, 0xC000, 0xE123, 0xF234, 0xFFF0, 0xFFFF, 0xFFFF },
		{ 0x0000, 0x091A, 0x3FFF, 0x4000, 0x8000, 0xC246, 0xE468, 0xFFE0, 0xFFFF, 0xFFFF },
		{ 0x0000, 0x048D, 0x1FFF, 0x2000, 0x4000, 0x6246, 0x88D1, 0xFF00, 0xFFF8, 0xFFFF },
		{ 0x0000, 0x0246, 0x0FFF, 0x1000, 0x2000, 0x3123, 0x4468, 0xC000, 0xCF80, 0xCFFF },
		{ 0xFFFF, 0xEDCB, 0x8000, 0x7FFF, 0x3FFF, 0x1EDC, 0x0DCB, 0x000F, 0x0000, 0x0000 },
		{ 0xFFFF, 0xF6E5, 0xC000, 0xBFFF, 0x7FFF, 0x3DB9, 0x1B97, 0x001F, 0x0000, 0x0000 },
		{ 0xFFFF, 0xFB72, 0xE000, 0xDFFF, 0xBFFF, 0x9DB9, 0x772E, 0x00FF, 0x0007, 0x0000 },
		{ 0xFFFF, 0xFDB9, 0xF000, 0xEFFF, 0xDFFF, 0xCEDC, 0xBB97, 0x3FFF, 0x307F, 0x3000 },
	};
	for (u32 f = 0; f < 8; f++)
		for (u32 i = 0; i < 10; i++)
			CHECK_EQ(gx_zcomp(f, zin[i]), zout[f][i]);
	//layout : pixel -> its even word , every word once
	static const u32 lay[][3] = { { 0, 0, 0 }, { 1, 0, 640 }, { 0, 1, 2 }, { 1, 1, 642 }, { 2, 0, 4 }, { 31, 5, 5822 }, { 32, 0, 1282 }, { 33, 1, 1920 }, { 63, 263, 337340 }, { 64, 2, 2624 }, { 639, 263, 337916 }, { 100, 131, 167752 } };
	for (const auto& l : lay)
		CHECK_EQ(gx_f2_idx(l[0], l[1]), l[2]);
	std::vector<u8> seen(SW_EFB_PIX);
	u32 dup = 0;
	for (u32 y = 0; y < GX_F2_H; y++)
		for (u32 x = 0; x < SW_EFB_W; x++)
		{
			u32 i = gx_f2_idx(x, y);
			dup += i + 1 >= SW_EFB_PIX || seen[i] || seen[i + 1];
			if (i + 1 < SW_EFB_PIX)
				seen[i] = seen[i + 1] = 1;
		}
	CHECK_EQ(dup, 0);
	//copy filter : tap i reads (line , sample) (-1 , 1) (-1 , 2) (0 , 0) (0 , 1) (0 , 2) (+1 , 0) (+1 , 1) , r = 8 (line - 9) +
	//2 sample + 1 (5 bits) ; coefficient 32 : half
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	for (u32 y = 9; y < 12; y++)
	{
		u32 s[3];
		for (u32 k = 0; k < 3; k++)
			s[k] = (8 * (y - 9) + 2 * k + 1) << 11;
		gx_f2_set(sw_efb + gx_f2_idx(4, y), s);
	}
	static const u32 tap[7][2] = { { 9, 1 }, { 9, 2 }, { 10, 0 }, { 10, 1 }, { 10, 2 }, { 11, 0 }, { 11, 1 } };
	for (u32 i = 0; i < 7; i++)
	{
		u32 f0 = i < 4 ? 32u << (6 * i) : 0, f1 = i >= 4 ? 32u << (6 * (i - 4)) : 0;
		bp(BP_COPY_FILTER0, f0);
		bp(BP_COPY_FILTER1, f1);
		copy(4, 10, 1, 1, 64, tctrl(6));
		u32 r = 8 * (tap[i][0] - 9) + 2 * tap[i][1] + 1;
		CHECK_EQ(g_r8(DST), 0xFF);
		CHECK_EQ(g_r8(DST + 1), ((r << 3 | r >> 2) * 32) >> 6);
	}
	//clear : lines 11 12 , pairs (10 , 11) (12 , 13) . line 11 gets line 10's old samples cleared , z less per sample
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	bp(BP_ZMODE, 1 | 1 << 1 | 1 << 4);
	bp(BP_CLEAR_AR, 0x00FF);
	bp(BP_CLEAR_Z, 0x800000);
	u32 c10[3] = { 1, 2, 3 }, z10[3] = { 0, 0xFFFF, 0 }, c11[3] = { 4, 5, 6 }, z11[3] = { 0xFFFF, 0xFFFF, 0xFFFF };
	gx_f2_set(sw_efb + gx_f2_idx(0, 10), c10);
	gx_f2_set(SW_EFB_Z + gx_f2_idx(0, 10), z10);
	gx_f2_set(sw_efb + gx_f2_idx(0, 11), c11);
	gx_f2_set(SW_EFB_Z + gx_f2_idx(0, 11), z11);
	copy(0, 11, 4, 2, 64, tctrl(6) | 1 << 11);
	u32 s[3];
	gx_f2_get(SW_EFB_Z + gx_f2_idx(0, 11), s);
	CHECK_EQ(s[0], 0);
	CHECK_EQ(s[1], 0x8000);
	CHECK_EQ(s[2], 0);
	gx_f2_get(sw_efb + gx_f2_idx(0, 11), s);
	CHECK_EQ(s[0], 0xF800);
	gx_f2_get(SW_EFB_Z + gx_f2_idx(0, 10), s);
	CHECK_EQ(s[1], 0xFFFF);
	gx_f2_get(sw_efb + gx_f2_idx(0, 10), s);
	CHECK_EQ(s[2], 3);
	bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
	bp(BP_COPY_FILTER1, 21);
}

static int gx_efb_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_efb : sw backend not active , skipped\n");
		return 0;
	}
	t_xfb();
	t_clear();
	t_tex();
	t_peek();
	t_pin();
	t_f2();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gx_efb, gx_efb_tests);
