//gx sw renderer , efb copies as a wii made them (r3 captures , docs/hw/GX_RASTER.md) : the clear from an odd y , the
//write order of texture blocks w/ a stride narrower than a row , odd heights w/ a vertical filter (the stale line
//buffer , not for z copies and format 2) . expected values : the wii's bytes (fnv-1a) or the clear's rows as the wii
//left them
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gc_context.h"
#include "gc/mem/mem.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define DST 0x00600000

static gx_snap S;
static u32 seqc = 0x60000000;

static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq = ++seqc;
}

static void st_default(u32 fmt)
{
	memset(&S, 0, sizeof(S));
	bp(BP_PE_CTRL, fmt);
	bp(BP_BLEND, 0x18);
	bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
	bp(BP_COPY_FILTER1, 21);
	bp(BP_COPY_YSCALE, 256);
	memset(sw_efb, 0, SW_EFB_PIX * 8);
	g_fill(DST, 0, 0x20000);
	u8 ring[SW_RING_BYTES] = {};
	sw_copy_ring(0, ring);
}

static void copy(u32 x, u32 y, u32 w, u32 h, u32 dst, u32 stride, u32 ctrl)
{
	bp(BP_COPY_SRC, x | y << 10);
	bp(BP_COPY_SIZE, (w - 1) | (h - 1) << 10);
	bp(BP_COPY_DST, dst >> 5);
	bp(BP_COPY_STRIDE, stride >> 5);
	bp(BP_COPY, ctrl);
	gx_be_sw.op(&S, BP_COPY);
}

//the efb as the r3 probes draw it : r x , g y , b x >> 8 | (y >> 8) << 2 | 0xA0 , a (x + 3 y) & 255
static void pattern(u32 fmt)
{
	for (u32 y = 0; y < SW_EFB_H; y++)
		for (u32 x = 0; x < SW_EFB_W; x++)
		{
			u8 c[4] = { (u8)x, (u8)y, (u8)(x >> 8 | (y >> 8) << 2 | 0xA0), (u8)(x + 3 * y) };
			sw_efb[y * SW_EFB_W + x] = sw_efb_enc(fmt, c);
		}
}

static u32 fnv(u32 pa, u32 n)
{
	u32 h = 0x811C9DC5;
	for (u32 i = 0; i < n; i++)
		h = (h ^ g_r8(pa + i)) * 0x01000193;
	return h;
}

//clears from an odd y (even h , rgb8 , r3 oy_3202 f0) : rows y - 1 .. y + h from x & ~1 , ((w - 1) | 3) + 1 wide ,
//F all , . none , e / o the pixel pairs (from x & ~1) w/ p even / odd
struct gxt_oyclr
{
	u16 x, y, w, h, cb;
	const char* rows;
};
static const gxt_oyclr gxt_oyclrs[] = {
	{ 11, 11, 21, 26, 1, "..FFFFFFFFFFFFFFFFFFFFFFFF.." },
	{ 132, 15, 7, 44, 0, "..FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF.." },
	{ 205, 9, 28, 8, 1, "..FFFFoo.." },
	{ 67, 79, 25, 10, 1, "..FFFFFFee.." },
	{ 516, 75, 31, 4, 0, "..FFee" },
	{ 588, 73, 2, 16, 1, "..FFFFFFFFFFFFoo.." },
	{ 13, 131, 29, 2, 0, "..oo" },
	{ 141, 129, 14, 6, 1, "..FFee.." },
	{ 387, 129, 24, 2, 1, "ee.." },
	{ 72, 195, 17, 12, 1, "..FFFFFFFFoo.." },
	{ 259, 203, 22, 12, 0, "..FFFFFFFFFFee" },
	{ 332, 203, 14, 4, 1, "..oo.." },
	{ 391, 333, 28, 16, 0, "..FFFFFFFFFFFFFFee" },
	{ 11, 399, 18, 14, 1, "..FFFFFFFFFFee.." },
	{ 67, 399, 12, 10, 0, "..FFFFFFFFoo" },
	{ 138, 395, 20, 14, 0, "..FFFFFFFFFFFFoo" },
};

static void t_oyclr()
{
	for (const gxt_oyclr& c : gxt_oyclrs)
	{
		st_default(SW_PF_RGB8);
		bp(BP_CLEAR_AR, 0xAA);
		bp(BP_CLEAR_GB, 0xBB << 8 | 0xCC);
		copy(c.x, c.y, c.w, c.h, DST, 1024, 6 << 4 | c.cb << 1 | 1 << 11);
		u32 x0 = c.x & ~1u, wc = ((c.w - 1) | 3) + 1;
		for (s32 r = -2; r <= (s32)c.h + 1; r++)
		{
			char k = r < -1 || r > (s32)c.h ? '.' : c.rows[r + 1];
			u32 y = c.y + r;
			for (u32 x = x0 - 2; x < x0 + wc + 2; x++)
			{
				bool in = x >= x0 && x < x0 + wc, p = ((x - x0) >> 1) & 1;
				bool want = in && (k == 'F' || (k == 'e' && !p) || (k == 'o' && p));
				CHECK_EQ(sw_efb[y * SW_EFB_W + x] == 0xAABBCC, want);
			}
		}
	}
}

//texture copies w/ a stride narrower than a row (r3 ovl2_8102 , rgb8 pattern , both clamps) : 16 pixel strips left to
//right , each top to bottom , the last write stays . fnv of the span the rows cover
struct gxt_ovl
{
	u16 x, y, w, h, ctrl, stride;
	u32 o, n, fnv;
};
static const gxt_ovl gxt_ovls[] = {
	{ 348, 372, 80, 8, 0x043, 32, 0x00000, 672, 0xF272D645 },
	{ 36, 376, 40, 12, 0x063, 64, 0x006C0, 768, 0xF46293A5 },
	{ 148, 76, 80, 12, 0x063, 32, 0x00E00, 1344, 0xEE751B05 },
	{ 196, 292, 80, 8, 0x043, 64, 0x01780, 704, 0x4F70A545 },
	{ 120, 40, 40, 8, 0x063, 64, 0x01E80, 704, 0x5B6FA415 },
	{ 164, 392, 48, 12, 0x063, 32, 0x02580, 832, 0xF7AFB0E5 },
	{ 4, 4, 48, 8, 0x043, 32, 0x02D00, 416, 0x0F6BFB45 },
	{ 300, 276, 80, 12, 0x043, 64, 0x032C0, 768, 0xD7F549C5 },
};

static void t_ovl()
{
	st_default(SW_PF_RGB8);
	pattern(SW_PF_RGB8);
	for (const gxt_ovl& c : gxt_ovls)
	{
		copy(c.x, c.y, c.w, c.h, DST + c.o, c.stride, c.ctrl);
		CHECK_EQ(fnv(DST + c.o, c.n), c.fnv);
	}
}

//every copy of a frame in order (r3 hr3_9301 part 1 p1f0 , rgba6 pattern , the ring 0 at the start) , fnv of the
//bytes the wii wrote for the checked ones : odd heights w/ a vertical filter , the line buffer's stale lines
struct gxt_stale
{
	u8 chk;
	u16 x, y, w, h;
	u32 ctrl, f0, f1, ys, stride, o, n, fnv;
};
static const gxt_stale gxt_stales[] = {
	{ 0, 65, 482, 26, 34, 0x00379, 0x595000, 0x00015, 256, 64, 0x00000, 320, 0x3D7CD7C5 },
	{ 0, 100, 434, 34, 9, 0x00150, 0x595000, 0x00015, 256, 288, 0x00340, 864, 0xC7706451 },
	{ 1, 4, 34, 182, 3, 0x05409, 0x107380, 0x03311, 251, 384, 0x008C0, 1152, 0x684A07C5 },
	{ 0, 472, 18, 23, 13, 0x04001, 0x14F10A, 0x0C382, 256, 64, 0x00F40, 832, 0x45DDFF5D },
	{ 1, 202, 406, 67, 43, 0x0011A, 0x3C0048, 0x08247, 256, 288, 0x01480, 3168, 0x0A2ABF39 },
	{ 1, 20, 80, 67, 55, 0x0750B, 0x452204, 0x1224F, 149, 160, 0x02300, 14880, 0x38DC8A20 },
	{ 1, 309, 430, 40, 51, 0x00131, 0x10D140, 0x07040, 256, 320, 0x05F40, 4160, 0x041B2227 },
	{ 1, 174, 8, 28, 13, 0x00093, 0x107004, 0x06208, 256, 128, 0x07180, 512, 0x44F47A77 },
	{ 0, 288, 414, 15, 41, 0x00212, 0x595000, 0x00015, 256, 32, 0x07580, 192, 0x7943DC49 },
	{ 1, 308, 32, 3, 23, 0x05081, 0xB2A810, 0x2DF4A, 256, 32, 0x07840, 736, 0x59953345 },
	{ 0, 205, 330, 29, 58, 0x0032B, 0x3C8011, 0x09342, 256, 64, 0x07D40, 512, 0x53878C95 },
	{ 0, 513, 512, 10, 9, 0x00279, 0x595000, 0x00015, 256, 32, 0x08140, 64, 0xFDDF06FA },
	{ 0, 57, 210, 37, 29, 0x00031, 0x595000, 0x00015, 256, 320, 0x08380, 2560, 0xBE26E55A },
	{ 0, 54, 20, 75, 52, 0x00398, 0x595000, 0x00015, 256, 160, 0x08F80, 1120, 0xBAE939B5 },
	{ 1, 188, 82, 67, 33, 0x05482, 0x046089, 0x0B092, 137, 160, 0x09600, 9600, 0x0E5DBBC5 },
	{ 1, 400, 134, 39, 57, 0x04183, 0x08A0CC, 0x11181, 256, 96, 0x0BD80, 5472, 0xFBB0F6C4 },
	{ 0, 456, 88, 31, 13, 0x0010B, 0x595000, 0x00015, 256, 128, 0x0D500, 256, 0x98BB035B },
	{ 0, 500, 46, 15, 30, 0x00053, 0x343010, 0x112CA, 256, 128, 0x0D800, 1024, 0x7893B579 },
	{ 1, 180, 272, 77, 11, 0x04482, 0x40B345, 0x10400, 149, 160, 0x0DE00, 2880, 0x751E7BEB },
	{ 1, 187, 292, 127, 5, 0x003A1, 0x48B53F, 0x39BB4, 256, 256, 0x0EB40, 256, 0x1F97EDC7 },
	{ 0, 106, 378, 75, 16, 0x00331, 0x595000, 0x00015, 256, 320, 0x0EE40, 640, 0x82E7D339 },
	{ 0, 302, 166, 59, 48, 0x07583, 0xAF2248, 0x22E0E, 80, 128, 0x0F2C0, 19328, 0x4276BC74 },
	{ 0, 394, 384, 43, 2, 0x05001, 0xC47440, 0x188AA, 256, 96, 0x14040, 192, 0x75A104C5 },
	{ 1, 515, 158, 105, 5, 0x06008, 0x24B086, 0x020C1, 256, 224, 0x14300, 1120, 0x80D6376C },
	{ 0, 90, 522, 80, 2, 0x0008B, 0x595000, 0x00015, 256, 320, 0x14980, 320, 0xFA74DD32 },
	{ 0, 524, 36, 20, 33, 0x00192, 0x595000, 0x00015, 256, 96, 0x14CC0, 864, 0xDB1ECF15 },
	{ 0, 365, 264, 74, 23, 0x000BA, 0x595000, 0x00015, 256, 608, 0x15240, 3648, 0x6FA905A4 },
	{ 1, 52, 442, 76, 41, 0x00109, 0x085292, 0x0E282, 256, 320, 0x16280, 1920, 0xED11E2A5 },
	{ 0, 215, 162, 281, 2, 0x0418B, 0x490200, 0x0B14E, 256, 576, 0x16C00, 1152, 0xA51AD3D1 },
	{ 0, 297, 170, 57, 18, 0x04403, 0x595000, 0x00015, 57, 128, 0x17280, 9856, 0x1A5F960B },
	{ 1, 170, 234, 79, 57, 0x06083, 0x08A14F, 0x0F14B, 256, 160, 0x19B00, 9120, 0xE81880E3 },
	{ 0, 591, 432, 30, 44, 0x00191, 0x595000, 0x00015, 256, 128, 0x1C0C0, 1408, 0xDAB59E51 },
	{ 1, 489, 366, 30, 53, 0x00169, 0x29C50E, 0x0E7E2, 256, 512, 0x1C840, 7168, 0xA7DC81C0 },
	{ 1, 498, 62, 16, 11, 0x002C0, 0xDDC073, 0x2E225, 256, 64, 0x1E640, 128, 0x248AFB9F },
	{ 0, 392, 416, 18, 28, 0x000B9, 0x14F251, 0x0E30B, 256, 160, 0x1E8C0, 1120, 0xB31E8949 },
	{ 0, 63, 150, 13, 20, 0x0023A, 0x00A2C0, 0x083C4, 256, 64, 0x1EF40, 192, 0x4747274E },
};

static void t_stale()
{
	st_default(SW_PF_RGBA6);
	pattern(SW_PF_RGBA6);
	u32 nc = 0;
	for (const gxt_stale& c : gxt_stales)
	{
		bp(BP_COPY_FILTER0, c.f0);
		bp(BP_COPY_FILTER1, c.f1);
		bp(BP_COPY_YSCALE, c.ys);
		copy(c.x, c.y, c.w, c.h, DST + c.o, c.stride, c.ctrl);
		if (!c.chk)
			continue;
		nc++;
		CHECK_EQ(fnv(DST + c.o, c.n), c.fnv);
	}
	CHECK_EQ(nc, 15);
}

//odd h w/ a vertical filter : the stale lines are a color copy's (formats 0/1) . z copies and format 2 read the usual
//lines (choice , not measured) : rows 0-2 of an h 3 copy are those of the h 4 one , w/o the clamps
static bool odd_same(u32 fmt)
{
	st_default(fmt);
	pattern(fmt == SW_PF_Z24 ? SW_PF_RGB8 : fmt);
	for (u32 i = 0; i < SW_EFB_PIX; i++)
		SW_EFB_Z[i] = (i * 2654435761u) >> 8;
	bp(BP_COPY_FILTER0, 8 | 8 << 6 | 16 << 12 | 16 << 18);
	bp(BP_COPY_FILTER1, 16 | 8 << 6 | 8 << 12);
	//rgba8 (6) , 32 x h from (64 , 100) : 8 blocks of 4x4 , 64 bytes (ar rows of 8 , gb rows of 8)
	copy(64, 100, 32, 3, DST, 512, 6 << 4);
	copy(64, 100, 32, 4, DST + 0x1000, 512, 6 << 4);
	bool same = true;
	for (u32 b = 0; b < 8; b++)
		for (u32 i = 0; i < 24; i++)
			for (u32 g = 0; g < 2; g++)
			{
				u32 o = b * 64 + g * 32 + i;
				same = same && g_r8(DST + o) == g_r8(DST + 0x1000 + o);
			}
	return same;
}

static void t_odd_exempt()
{
	CHECK(!odd_same(SW_PF_RGB8));
	CHECK(odd_same(SW_PF_Z24));
	CHECK(odd_same(SW_PF_RGB565));
}

static int gx_copy_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_copy : sw backend not active , skipped\n");
		return 0;
	}
	t_oyclr();
	t_ovl();
	t_stale();
	t_odd_exempt();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gx_copy, gx_copy_tests);
