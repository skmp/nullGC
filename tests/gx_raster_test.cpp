//gx sw renderer , raster + pe : fill rule (shared edges hit once , both windings) , scissor + offset ,
//tile binning , perspective correct attributes , z compare modes / update / early vs late , blend factors ,
//subtract (does nothing) , logic ops , update masks , dst alpha , efb formats , dither , fog types + range adjust
//the backend is driven directly w/ hand made su triangles and a test shader (sw_shade_hook : color 0 , z ,
//alpha below a threshold killed) , expected values worked out by hand from the register descriptions
//(see sw/*.cpp headers for the documented choices)
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/setup/fog.h"
#include <math.h>

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

static gx_snap S;
static u32 seqc = 0x40000000;
static u32 kill_below;
static gx_quad last_q;

static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq = ++seqc;
}

static void shade(const gx_quad* in, gx_quad_out* o)
{
	o->mask = in->mask;
	o->zf = gx_fog_z(in->zf, in->mask);
	for (u32 i = 0; i < 4; i++)
	{
		for (u32 c = 0; c < 4; c++)
		{
			s32 v = in->clr[0][i][c];
			o->c[i][c] = (u8)(v < 0 ? 0 : v > 255 ? 255
			                                      : v);
		}
		o->z[i] = in->z[i];
		if (o->c[i][3] < kill_below)
			o->mask &= ~(1u << i);
	}
	last_q = *in;
}

//rgb8 , 1 color , full scissor , no offset , color+alpha update , both fields , identity copy filter
static void st_default()
{
	memset(&S, 0, sizeof(S));
	bp(BP_GENMODE, 1 << 4);
	bp(BP_SCISSOR_TL, 342 | 342 << 12);
	bp(BP_SCISSOR_BR, (342 + 527) | (342 + 639) << 12);
	bp(BP_SCISSOR_OFS, 171 | 171 << 10);
	bp(BP_BLEND, 0x18);
	bp(BP_FIELD_MASK, 3);
	memset(sw_efb, 0, SW_EFB_PIX * 8);
	kill_below = 0;
	sw_shade_hook = shade;
}

//efb pixel coords (+ the 342 bias) -> su
static gx_svtx V(f64 x, f64 y, u32 rgba, f32 z = 0, f32 w = 1)
{
	gx_svtx v;
	memset(&v, 0, sizeof(v));
	v.x = (s32)floor((x + 342) * 12 + 0.5);
	v.y = (s32)floor((y + 342) * 12 + 0.5);
	v.z = z;
	v.w = w;
	for (u32 c = 0; c < 4; c++)
		v.clr[0][c] = (f32)((rgba >> (24 - c * 8)) & 255);
	for (u32 t = 0; t < 8; t++)
		v.tex[t][2] = 1;
	return v;
}

static void tri(const gx_svtx& a, const gx_svtx& b, const gx_svtx& c)
{
	gx_tri t;
	t.v[0] = a;
	t.v[1] = b;
	t.v[2] = c;
	t.flags = 0;
	gx_be_sw.draw(&S, &t, 1);
}

static void rect(f64 x0, f64 y0, f64 x1, f64 y1, u32 rgba, f32 z = 0)
{
	gx_tri t[2];
	t[0].v[0] = V(x0, y0, rgba, z);
	t[0].v[1] = V(x1, y0, rgba, z);
	t[0].v[2] = V(x1, y1, rgba, z);
	t[1].v[0] = V(x0, y0, rgba, z);
	t[1].v[1] = V(x1, y1, rgba, z);
	t[1].v[2] = V(x0, y1, rgba, z);
	t[0].flags = t[1].flags = 0;
	gx_be_sw.draw(&S, t, 2);
}

static u32 px(u32 x, u32 y)
{
	return sw_efb[y * SW_EFB_W + x];
}
static u32 pz(u32 x, u32 y)
{
	return SW_EFB_Z[y * SW_EFB_W + x];
}
//rgb565_z16 : sample k of pixel (x , y) , color or z (gx_efb.h)
static u32 ps(u32 x, u32 y, u32 k, bool z = false)
{
	u32 s[3];
	gx_f2_get((z ? SW_EFB_Z : sw_efb) + gx_f2_idx(x, y), s);
	return s[k];
}

//additive blend (one , one) : a pixel's red counts how often it was drawn
#define BLEND_ADD (0x18 | 1 | 1 << 8 | 1 << 5)

static void t_fill_rule()
{
	st_default();
	bp(BP_BLEND, BLEND_ADD);
	//edges through pixel centers : left/top in , right/bottom out , the diagonal once
	rect(10.5, 5.5, 20.5, 15.5, 0x01010101);
	u32 bad = 0;
	for (u32 y = 0; y < 30; y++)
		for (u32 x = 0; x < 30; x++)
		{
			u32 want = x >= 10 && x <= 19 && y >= 5 && y <= 14 ? 1 : 0;
			bad += (px(x, y) >> 16) != want;
		}
	CHECK_EQ(bad, 0);
	//the other winding , the same pixels
	st_default();
	bp(BP_BLEND, BLEND_ADD);
	tri(V(10.5, 5.5, 0x01010101), V(10.5, 15.5, 0x01010101), V(20.5, 15.5, 0x01010101));
	tri(V(10.5, 5.5, 0x01010101), V(20.5, 15.5, 0x01010101), V(20.5, 5.5, 0x01010101));
	bad = 0;
	for (u32 y = 0; y < 30; y++)
		for (u32 x = 0; x < 30; x++)
		{
			u32 want = x >= 10 && x <= 19 && y >= 5 && y <= 14 ? 1 : 0;
			bad += (px(x, y) >> 16) != want;
		}
	CHECK_EQ(bad, 0);
	//a fan of 12 around a center , odd subpixel positions : nothing twice , the inside all once
	st_default();
	bp(BP_BLEND, BLEND_ADD);
	gx_svtx c = V(100.5, 100.5, 0x01010101);
	const f64 pts[12][2] = { { 130, 100.5 }, { 126.0625, 115.25 }, { 115.5, 126.0625 }, { 100.5, 130.5 }, { 85.1875, 126 }, { 74.5, 115.5 }, { 70.3125, 100.5 }, { 74.5, 85.4375 }, { 85.5, 74.5 }, { 100.5, 70.5 }, { 115.125, 74.9375 }, { 126.5, 85.5 } };
	for (u32 i = 0; i < 12; i++)
		tri(c, V(pts[i][0], pts[i][1], 0x01010101), V(pts[(i + 1) % 12][0], pts[(i + 1) % 12][1], 0x01010101));
	u32 twice = 0, holes = 0;
	for (u32 y = 60; y < 140; y++)
		for (u32 x = 60; x < 140; x++)
		{
			u32 n = px(x, y) >> 16;
			twice += n > 1;
			if (x >= 85 && x <= 115 && y >= 85 && y <= 115)
				holes += n != 1;
		}
	CHECK_EQ(twice, 0);
	CHECK_EQ(holes, 0);
	//a triangle w/o area draws nothing
	tri(V(0, 0, 0xFFFFFFFF), V(50, 50, 0xFFFFFFFF), V(100, 100, 0xFFFFFFFF));
	CHECK_EQ(px(25, 25), 0);
}

static void t_scissor()
{
	st_default();
	bp(BP_SCISSOR_TL, (342 + 30) | (342 + 20) << 12);
	bp(BP_SCISSOR_BR, (342 + 39) | (342 + 29) << 12);
	rect(0, 0, 100, 100, 0xFF0000FF);
	u32 bad = 0;
	for (u32 y = 0; y < 60; y++)
		for (u32 x = 0; x < 60; x++)
		{
			bool in = x >= 20 && x <= 29 && y >= 30 && y <= 39;
			bad += px(x, y) != (in ? 0xFF0000u : 0u);
		}
	CHECK_EQ(bad, 0);
	//offset 10 , 4 : su (342 + 50 , 342 + 50) lands on efb (40 , 46) , the scissor is in su space
	st_default();
	bp(BP_SCISSOR_OFS, (342 + 10) / 2 | ((342 + 4) / 2) << 10);
	bp(BP_SCISSOR_TL, (342 + 50) | (342 + 50) << 12);
	rect(50, 50, 60, 60, 0x00FF00FF);
	bad = 0;
	for (u32 y = 30; y < 70; y++)
		for (u32 x = 30; x < 70; x++)
		{
			bool in = x >= 40 && x <= 49 && y >= 46 && y <= 55;
			bad += px(x, y) != (in ? 0x00FF00u : 0u);
		}
	CHECK_EQ(bad, 0);
	//empty scissor
	st_default();
	bp(BP_SCISSOR_BR, (342 + 9) | (342 + 9) << 12);
	bp(BP_SCISSOR_TL, (342 + 10) | (342 + 10) << 12);
	rect(0, 0, 100, 100, 0xFFFFFFFF);
	CHECK_EQ(px(10, 10), 0);
}

//one batch over every tile : each pixel once ; overlapping triangles in a batch keep their order
static void t_tiles()
{
	st_default();
	bp(BP_BLEND, BLEND_ADD);
	rect(0, 0, 640, 528, 0x01010101);
	u32 bad = 0;
	for (u32 i = 0; i < SW_EFB_PIX; i++)
		bad += sw_efb[i] != 0x010101;
	CHECK_EQ(bad, 0);
	st_default();
	gx_tri t[3];
	const u32 col[3] = { 0xFF000000, 0x00FF0000, 0x0000FF00 };
	for (u32 i = 0; i < 3; i++)
	{
		t[i].v[0] = V(5 + i * 10, 3, col[i]);
		t[i].v[1] = V(300, 40 + i * 7, col[i]);
		t[i].v[2] = V(20, 200 - i * 9, col[i]);
		t[i].flags = 0;
	}
	gx_be_sw.draw(&S, t, 3);
	//(60 , 60) is inside all three , the last wins
	CHECK_EQ(px(60, 60), 0x0000FF);
	CHECK_EQ(px(33, 33), 0x0000FF);
}

//only pixel (31 , 0) in the scissor : the shader's last quad is (30 , 0) , mask 2
static void persp_st(u32 ntex)
{
	st_default();
	bp(BP_GENMODE, ntex | 1 << 4);
	bp(BP_TC_SCALE, 255);
	bp(BP_TC_SCALE + 1, 127);
	bp(BP_SCISSOR_TL, (342 + 0) | (342 + 31) << 12);
	bp(BP_SCISSOR_BR, (342 + 0) | (342 + 31) << 12);
	memset(&last_q, 0, sizeof(last_q));
}

static void t_persp()
{
	sw_shade_hook = shade;
	//s 0 -> 1 and red 0 -> 255 along x , w 1 -> 3
	gx_svtx a = V(0, 0, 0x000000FF, 0, 1), b = V(64, 0, 0xFF0000FF, 0, 3), c = V(0, 64, 0x000000FF, 0, 1);
	b.tex[0][0] = 1;
	persp_st(1);
	tri(a, b, c);
	CHECK_EQ(last_q.x, 30);
	CHECK_EQ(last_q.y, 0);
	CHECK_EQ(last_q.mask, 2);
	//pixel (31 , 0) , center (31.5 , 0.5) : screen weights l1 = 31.5/64 , l2 = 0.5/64 , perspective
	//p1 = (l1 / w1) / (l0 / w0 + l1 / w1 + l2 / w2)
	f64 l1 = 31.5 / 64;
	f64 p1 = (l1 / 3) / ((1 - l1) + l1 / 3);
	CHECK(fabs(last_q.tc[0][1][0] - p1 * 256 * 128) <= 1);
	//colors are linear in screen space , floored , the setup's cuts lose up to 2 more
	CHECK(last_q.clr[0][1][0] <= l1 * 255 && last_q.clr[0][1][0] >= l1 * 255 - 3);
	//pixel 0 of the quad is outside the scissor but gets its attributes (lod)
	l1 = 30.5 / 64;
	f64 m1 = (l1 / 3) / ((1 - l1) + l1 / 3);
	CHECK(fabs(last_q.tc[0][0][0] - m1 * 256 * 128) <= 1);
	//s and q both 2 at b , 1 elsewhere : s/q 1 everywhere (one s17.7 step under)
	b.tex[0][0] = 1;//the xf's s / q
	b.tex[0][2] = 2;
	a.tex[0][0] = 1;
	c.tex[0][0] = 1;
	persp_st(1);
	tri(a, b, c);
	CHECK_EQ(last_q.tc[0][1][0], 256 * 128 - 1);
	CHECK_EQ(last_q.tc[0][0][0], 256 * 128 - 1);
	//z is linear in screen space : 0 .. 0x100000 over 64 pixels , the cuts lose a little
	persp_st(0);
	tri(V(0, 0, 0xFFFFFFFF, 0, 1), V(64, 0, 0xFFFFFFFF, 1048576.0f, 3), V(0, 64, 0xFFFFFFFF, 0, 1));
	CHECK(last_q.z[1] <= 1048576 * 63 / 128 && last_q.z[1] >= 1048576 * 63 / 128 - 3);
	sw_shade_hook = 0;
}

static void zfill(u32 z)
{
	for (u32 i = 0; i < 64 * SW_EFB_W; i++)
		SW_EFB_Z[i] = z;
}

static void t_z()
{
	//func : never less equal lequal greater nequal gequal always , vs stored 0x800000
	const u32 zin[3] = { 0x7FFFFF, 0x800000, 0x800001 };
	const u8 pass[8][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 } };
	for (u32 f = 0; f < 8; f++)
		for (u32 k = 0; k < 3; k++)
			for (u32 upd = 0; upd < 2; upd++)
			{
				st_default();
				zfill(0x800000);
				bp(BP_ZMODE, 1 | f << 1 | upd << 4);
				rect(0, 0, 8, 8, 0xFFFFFFFF, (f32)zin[k]);
				bool p = pass[f][k];
				CHECK_EQ(px(3, 3), p ? 0xFFFFFF : 0);
				CHECK_EQ(pz(3, 3), p && upd ? zin[k] : 0x800000);
			}
	//z off : no test , no write
	st_default();
	SW_EFB_Z[0] = 5;
	bp(BP_ZMODE, 0 << 1 | 1 << 4);
	rect(0, 0, 2, 2, 0xFFFFFFFF, 100);
	CHECK_EQ(px(0, 0), 0xFFFFFF);
	CHECK_EQ(pz(0, 0), 5);
	//z clamped to 24 bits
	st_default();
	bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
	rect(0, 0, 2, 2, 0xFFFFFFFF, 2e7f);
	CHECK_EQ(pz(0, 0), 0xFFFFFF);
	rect(0, 0, 2, 2, 0xFFFFFFFF, -5);
	CHECK_EQ(pz(0, 0), 0);
	//rgb565_z16 : z format 0 stores the top 16 bits in every sample , 3 : 4 bit exponent (the leading 1s) , 12 mantissa
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
	rect(0, 0, 2, 2, 0xFFFFFFFF, (f32)0x123456);
	for (u32 k = 0; k < 3; k++)
		CHECK_EQ(ps(0, 0, k, true), 0x1234);
	bp(BP_PE_CTRL, SW_PF_RGB565 | 3 << 3);
	rect(0, 0, 2, 2, 0xFFFFFFFF, (f32)0xF23456);
	CHECK_EQ(ps(1, 1, 2, true), gx_zcomp(3, 0xF23456));
	CHECK_EQ(ps(1, 1, 2, true), 4u << 12 | (0xF23456 >> 7 & 0xFFF));
	//z formats 4-7 store the inverse : greater passes a nearer z
	bp(BP_PE_CTRL, SW_PF_RGB565 | 4 << 3);
	bp(BP_ZMODE, 1 | 4 << 1 | 1 << 4);
	rect(0, 0, 2, 2, 0xFFFFFFFF, (f32)0x100000);
	rect(0, 0, 2, 2, 0xFFFFFFFF, (f32)0x200000);
	CHECK_EQ(ps(0, 1, 0, true), ~0x1000u & 0xFFFF);
	//format 0 : the z format does nothing
	st_default();
	bp(BP_PE_CTRL, 5 << 3);
	bp(BP_ZMODE, 1 | 7 << 1 | 1 << 4);
	rect(0, 0, 2, 2, 0xFFFFFFFF, (f32)0x123456);
	CHECK_EQ(pz(0, 0), 0x123456);
	//early z : an alpha killed pixel still writes z , late : not
	sw_shade_hook = shade;
	kill_below = 128;
	for (u32 early = 0; early < 2; early++)
	{
		st_default();
		kill_below = 128;
		zfill(0x800000);
		bp(BP_PE_CTRL, early << 6);
		bp(BP_ZMODE, 1 | 1 << 1 | 1 << 4);
		rect(0, 0, 4, 4, 0xFFFFFF00, 0x100);
		CHECK_EQ(px(1, 1), 0);
		CHECK_EQ(pz(1, 1), early ? 0x100 : 0x800000);
		//early fail : the shader doesn't see the pixel
		memset(&last_q, 0, sizeof(last_q));
		rect(0, 0, 2, 2, 0xFFFFFFFF, 0x900000);
		CHECK_EQ(px(0, 0), 0);
		CHECK(early ? last_q.mask == 0 : last_q.mask != 0);
	}
	kill_below = 0;
	sw_shade_hook = 0;
}

//bounding box (a wii's pe 0x10-0x16) : x & ~1 .. x | 1 , y the same ; bp 0x43 bit 6 counts covered pixels , clear
//only ones past the alpha + z tests ; field mask and update masks don't matter
static void bbox(u16 v[4], u32 early, u32 kill, u32 zm, u32 field, f64 x0, f64 y0, f64 x1, f64 y1, u32 fmt = 0)
{
	st_default();
	kill_below = kill;
	sw_shade_hook = shade;
	zfill(0x800000);
	bp(BP_PE_CTRL, fmt | early << 6);
	bp(BP_ZMODE, zm);
	bp(BP_FIELD_MASK, field);
	bp(BP_BLEND, 0);
	gx_be_sw.bbox_set(0, 0x3FF, 0);
	gx_be_sw.bbox_set(1, 0x3FF, 0);
	rect(x0, y0, x1, y1, 0xFFFFFF80, 0x100);
	gx_be_sw.bbox_get(v);
}

static void t_bbox()
{
	u16 v[4];
	//5..9 x 3..6 -> 4..9 , 2..7
	for (u32 early = 0; early < 2; early++)
	{
		bbox(v, early, 0, 0, 3, 5, 3, 10, 7);
		CHECK(v[0] == 4 && v[1] == 9 && v[2] == 2 && v[3] == 7);
		//nothing on the odd lines , no updates : the same
		bbox(v, early, 0, 0, 2, 5, 3, 10, 7);
		CHECK(v[0] == 4 && v[1] == 9 && v[2] == 2 && v[3] == 7);
		bbox(v, early, 0, 0, 0, 5, 3, 10, 7);
		CHECK(v[0] == 4 && v[1] == 9 && v[2] == 2 && v[3] == 7);
		//alpha killed : early still counts , late not
		bbox(v, early, 255, 0, 3, 5, 3, 10, 7);
		CHECK(early ? v[0] == 4 && v[3] == 7 : v[0] == 0x3FF && v[1] == 0);
		//z never : early counts , late not ; z less , 0x100 < 0x800000 : both
		bbox(v, early, 0, 1, 3, 5, 3, 10, 7);
		CHECK(early ? v[0] == 4 && v[3] == 7 : v[0] == 0x3FF && v[1] == 0);
		bbox(v, early, 0, 1 | 1 << 1, 3, 5, 3, 10, 7);
		CHECK(v[0] == 4 && v[1] == 9 && v[2] == 2 && v[3] == 7);
		//a second rect widens it
		rect(20, 30, 21, 31, 0xFFFFFF80, 0x100);
		gx_be_sw.bbox_get(v);
		CHECK(v[0] == 4 && v[1] == 21 && v[2] == 2 && v[3] == 31);
	}
	//rgb565_z16 (format 2) counts the same pixels (choice , not measured : its pe path , sw_pe.cpp)
	for (u32 early = 0; early < 2; early++)
	{
		bbox(v, early, 0, 0, 3, 5, 3, 10, 7, 2);
		CHECK(v[0] == 4 && v[1] == 9 && v[2] == 2 && v[3] == 7);
		bbox(v, early, 255, 0, 3, 5, 3, 10, 7, 2);
		CHECK(early ? v[0] == 4 && v[3] == 7 : v[0] == 0x3FF && v[1] == 0);
	}
	//a draw w/ nothing counted keeps the reset
	bbox(v, 0, 255, 0, 3, 5, 3, 10, 7);
	CHECK(v[0] == 0x3FF && v[1] == 0 && v[2] == 0x3FF && v[3] == 0);
	gx_be_sw.bbox_set(0, 0x3FE, 0);
	gx_be_sw.bbox_set(1, 0x3FE, 0);
	kill_below = 0;
	sw_shade_hook = 0;
}

static void fill(u32 v)
{
	for (u32 i = 0; i < 64 * SW_EFB_W; i++)
		sw_efb[i] = v;
}

static void t_blend()
{
	//src alpha / inv src alpha : (200 100 50 a 64) over (100 150 200) -> 125 137 162 : the factors 64 and 191 + 1 ,
	//one sum , cut
	st_default();
	fill(100 << 16 | 150 << 8 | 200);
	bp(BP_BLEND, 0x18 | 1 | 4 << 8 | 5 << 5);
	rect(0, 0, 4, 4, 0xC8643240);
	CHECK_EQ(px(1, 1), 125u << 16 | 137 << 8 | 162);
	//dst color * src (multiply) : 200 * 100 / 255 = 78.4 -> 78 , 100 * 150 -> 58.98 -> 58 , 50 * 200 -> 39.2 -> 39
	st_default();
	fill(100 << 16 | 150 << 8 | 200);
	bp(BP_BLEND, 0x18 | 1 | 2 << 8 | 0 << 5);
	rect(0, 0, 4, 4, 0xC8643240);
	CHECK_EQ(px(1, 1), 78u << 16 | 58 << 8 | 39);
	//one / one saturates
	st_default();
	fill(100 << 16 | 150 << 8 | 200);
	bp(BP_BLEND, BLEND_ADD);
	rect(0, 0, 4, 4, 0xC8643240);
	CHECK_EQ(px(1, 1), 255u << 16 | 250 << 8 | 250);
	//subtract : does nothing , the same as one / one (two checks on a wii)
	st_default();
	fill(100 << 16 | 150 << 8 | 200);
	bp(BP_BLEND, 0x18 | 1 | 1 << 11 | 1 << 8 | 1 << 5);
	rect(0, 0, 4, 4, 0xC8643240);
	CHECK_EQ(px(1, 1), 255u << 16 | 250 << 8 | 250);
	//logic ops (blend off)
	for (u32 op = 0; op < 16; op++)
	{
		st_default();
		fill(100 << 16 | 150 << 8 | 200);
		bp(BP_BLEND, 0x18 | 2 | op << 12);
		rect(0, 0, 4, 4, 0xC8643240);
		u32 s[3] = { 200, 100, 50 }, d[3] = { 100, 150, 200 }, w = 0;
		for (u32 c = 0; c < 3; c++)
		{
			u32 r;
			switch (op)
			{
			case 0:
				r = 0;
				break;
			case 1:
				r = s[c] & d[c];
				break;
			case 2:
				r = s[c] & ~d[c];
				break;
			case 3:
				r = s[c];
				break;
			case 4:
				r = ~s[c] & d[c];
				break;
			case 5:
				r = d[c];
				break;
			case 6:
				r = s[c] ^ d[c];
				break;
			case 7:
				r = s[c] | d[c];
				break;
			case 8:
				r = ~(s[c] | d[c]);
				break;
			case 9:
				r = ~(s[c] ^ d[c]);
				break;
			case 10:
				r = ~d[c];
				break;
			case 11:
				r = s[c] | ~d[c];
				break;
			case 12:
				r = ~s[c];
				break;
			case 13:
				r = ~s[c] | d[c];
				break;
			case 14:
				r = ~(s[c] & d[c]);
				break;
			default:
				r = 255;
				break;
			}
			w = w << 8 | (r & 255);
		}
		CHECK_EQ(px(1, 1), w);
	}
	//rgba6 : color update only , then alpha update only , dst alpha
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGBA6);
	fill(0x2A);
	bp(BP_BLEND, 0x08);
	rect(0, 0, 4, 4, 0xFF000011);
	CHECK_EQ(px(1, 1), 63u << 18 | 0x2A);
	bp(BP_BLEND, 0x10);
	rect(0, 0, 4, 4, 0x00FF00FF);
	CHECK_EQ(px(1, 1), 63u << 18 | 63);
	bp(BP_BLEND, 0x18);
	bp(BP_CONST_ALPHA, 1 << 8 | 0x80);
	rect(0, 0, 4, 4, 0x0000FFFF);
	CHECK_EQ(px(1, 1), 63u << 6 | 32);
	//dst alpha in rgba6 , dst alpha factor : a 32 -> 130 (32 << 2 | 32 >> 4)
	bp(BP_CONST_ALPHA, 0);
	bp(BP_BLEND, 0x18 | 1 | 6 << 8 | 0 << 5);
	rect(0, 0, 4, 4, 0xFCFCFCFC);
	//252 * 131 >> 8 = 128 -> 32 (6 bit)
	CHECK_EQ(px(1, 1), 32u << 18 | 32 << 12 | 32 << 6 | 32);
	//rgb8 has no alpha , dst alpha reads 255 : inv dst alpha is 0
	st_default();
	fill(0x102030);
	bp(BP_BLEND, 0x18 | 1 | 7 << 8 | 1 << 5);
	rect(0, 0, 4, 4, 0xFFFFFFFF);
	CHECK_EQ(px(1, 1), 0x102030);
	//rgb565 : truncated , in all 3 samples
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	rect(0, 0, 4, 4, 0xFF8000FF);
	CHECK_EQ(ps(1, 1, 0), 31u << 11 | 32 << 5);
	CHECK_EQ(ps(1, 1, 1), 31u << 11 | 32 << 5);
	//the raw words (format 0 view) of pixel (1 , 1) : row 1 , columns 2 3 , s1[7:0] << 16 | s0 , s2 << 8 | s1[15:8]
	CHECK_EQ(px(2, 1), 0xFC00);
	CHECK_EQ(px(3, 1), 0xFC00FC);
	//field mask : bit 0 even lines only , bit 1 odd lines only (pin/fog on a wii)
	st_default();
	bp(BP_FIELD_MASK, 2);
	rect(0, 0, 4, 4, 0xFFFFFFFF);
	CHECK_EQ(px(1, 0), 0);
	CHECK_EQ(px(1, 1), 0xFFFFFF);
	CHECK_EQ(px(1, 2), 0);
	CHECK_EQ(px(1, 3), 0xFFFFFF);
	st_default();
	bp(BP_FIELD_MASK, 1);
	rect(0, 0, 4, 4, 0xFFFFFFFF);
	CHECK_EQ(px(1, 0), 0xFFFFFF);
	CHECK_EQ(px(1, 1), 0);
	CHECK_EQ(px(1, 2), 0xFFFFFF);
	CHECK_EQ(px(1, 3), 0);
}

static void t_dither()
{
	//rgba6 , 129 : v + d - (v >> 6) = 127 + d , >> 2 : 31 at bayer 0 , 32 at 1-3 ; 0 / 255 stay
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGBA6);
	bp(BP_BLEND, 0x18 | 4);
	rect(0, 0, 4, 4, 0x8100FFFF);
	for (u32 y = 0; y < 2; y++)
		for (u32 x = 0; x < 2; x++)
		{
			u32 r = x == 0 && y == 0 ? 31 : 32;
			CHECK_EQ(px(x, y), r << 18 | 0 << 12 | 63 << 6 | 63);
		}
	//rgb565 , red 5 bits : 129 + d - 4 , d = 2 bayer + ((x >> 1 ^ y >> 1) & 1) (the 4x4 matrix , r4 p2bl on a wii) ,
	//>> 3 : 15 at d 0 1 (125 , 127) , 16 at 4 , 6 ; 131 : 16 from d 1 , (2 , 0) is 1
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	bp(BP_BLEND, 0x18 | 4);
	rect(0, 0, 4, 4, 0x810000FF);
	CHECK_EQ(ps(0, 0, 0) >> 11, 15);
	CHECK_EQ(ps(1, 0, 0) >> 11, 16);
	CHECK_EQ(ps(0, 1, 0) >> 11, 16);
	CHECK_EQ(ps(1, 1, 0) >> 11, 15);
	rect(0, 0, 4, 4, 0x830000FF);
	CHECK_EQ(ps(0, 0, 0) >> 11, 15);
	CHECK_EQ(ps(2, 0, 0) >> 11, 16);
	CHECK_EQ(ps(2, 2, 0) >> 11, 15);
	//rgb8 ignores it
	st_default();
	bp(BP_BLEND, 0x18 | 4);
	rect(0, 0, 4, 4, 0x810000FF);
	CHECK_EQ(px(0, 0), 0x810000);
}

//fog a / c register : the top 19 bits of the single + sign
static u32 fogf(f32 f)
{
	u32 b;
	memcpy(&b, &f, 4);
	return (b >> 12 & 0x7FFFF) | (b >> 31) << 19;
}

static void t_fog()
{
	//ortho , a 1 , c 0 , shift 0 : fog = z / 2^24 , 0x800000 -> 0.5
	//200 * f >> 8 rounded , f 129 129 129 241 193 15 63 (gx_setup_test)
	const u32 want[8] = { 0, 101, 101, 101, 188, 151, 12, 49 };
	for (u32 type = 1; type < 8; type++)
	{
		st_default();
		bp(BP_FOG0, fogf(1.0f));
		bp(BP_FOG0 + 1, 0);
		bp(BP_FOG0 + 2, 0);
		bp(BP_FOG0 + 3, fogf(0.0f) | 1 << 20 | type << 21);
		bp(BP_FOG_COLOR, 200 << 16 | 100 << 8 | 0);
		rect(0, 0, 4, 4, 0x000000FF, (f32)0x800000);
		CHECK_EQ(px(1, 1) >> 16, want[type]);
	}
	//linear , green half of red
	st_default();
	bp(BP_FOG0, fogf(1.0f));
	bp(BP_FOG0 + 3, 1 << 20 | 2 << 21);
	bp(BP_FOG_COLOR, 200 << 16 | 100 << 8 | 0);
	rect(0, 0, 4, 4, 0x000000FF, (f32)0x800000);
	CHECK_EQ(px(1, 1), 101u << 16 | 50 << 8);
	//c shifts it : f = 0.5 - 0.25
	bp(BP_FOG0 + 3, fogf(0.25f) | 1 << 20 | 2 << 21);
	rect(0, 0, 4, 4, 0x000000FF, (f32)0x800000);
	CHECK_EQ(px(1, 1) >> 16, 50);
	//the shift does nothing in ortho : a 0.25 * 0.5 = 0.125 , f 32
	bp(BP_FOG0, fogf(0.25f));
	bp(BP_FOG0 + 2, 2);
	bp(BP_FOG0 + 3, 1 << 20 | 2 << 21);
	rect(0, 0, 4, 4, 0x000000FF, (f32)0x800000);
	CHECK_EQ(px(1, 1) >> 16, 25);
	//range adjust : center 100 , K 1 at 32 pixels , 2 at 64 , z 0.25 : 0.25 at x 100 , 41 pixels off (quad 140 , 141)
	//K = (256 * 23 + 512 * 9 + 16) >> 5 = 328 , f = 656 >> 3 = 82
	st_default();
	bp(BP_FOG0, fogf(1.0f));
	bp(BP_FOG0 + 3, 1 << 20 | 2 << 21);
	bp(BP_FOG_COLOR, 200 << 16);
	bp(BP_FOG_RANGE, (342 + 100) | 1 << 10);
	bp(BP_FOG_RANGE_K, 256 | 512 << 12);
	for (u32 i = 1; i < 5; i++)
		bp(BP_FOG_RANGE_K + i, 256 | 256 << 12);
	rect(96, 0, 144, 4, 0x000000FF, (f32)0x400000);
	CHECK_EQ(px(100, 1) >> 16, 50);
	CHECK_EQ(px(140, 1) >> 16, 64);
	CHECK_EQ(px(141, 0) >> 16, 64);
	//perspective , the sdk's parameters for near 1 far 100 , fog 10 .. 50 , eye depth 30 -> 0.5
	f64 n = 1, f = 100, s = 10, e = 50;
	f64 a = f * n / ((f - n) * (e - s)), b = f / (f - n), c = s / (e - s);
	s32 bs = 0;
	f64 bm = b;
	while (bm > 1)
	{
		bm /= 2;
		bs++;
	}
	while (bm > 0 && bm < 0.5)
	{
		bm *= 2;
		bs--;
	}
	a = a / (f64)(1 << (bs + 1));
	st_default();
	bp(BP_FOG0, fogf((f32)a));
	bp(BP_FOG0 + 1, (u32)(bm * 8388608.0 + 0.5));
	bp(BP_FOG0 + 2, (u32)(bs + 1));
	bp(BP_FOG0 + 3, fogf((f32)c) | 2 << 21);
	bp(BP_FOG_COLOR, 200 << 16);
	f64 zs = b * (1 - n / 30);
	rect(0, 0, 4, 4, 0x000000FF, (f32)floor(zs * 16777216 + 0.5));
	u32 r = px(1, 1) >> 16;
	CHECK(r >= 99 && r <= 101);
	//one z a quad : z = 2^18 x + 2^15 , f = 4 x + 1/2 : the center's x for all 4 pixels , a quad cut by the scissor :
	//its pixel's x
	st_default();
	bp(BP_FOG0, fogf(1.0f));
	bp(BP_FOG0 + 3, 1 << 20 | 2 << 21);
	bp(BP_FOG_COLOR, 255 << 16);
	bp(BP_SCISSOR_TL, 342 | (342 + 3) << 12);
	tri(V(0, 0, 0xFF, 32768), V(64, 0, 0xFF, 16777216.0f + 32768), V(0, 64, 0xFF, 32768));
	CHECK_EQ(px(2, 0), 0);
	//x 3.5 : 14 , the center 5 : 20
	CHECK_EQ(px(3, 0) >> 16, 14);
	CHECK_EQ(px(3, 1) >> 16, 14);
	CHECK_EQ(px(4, 0) >> 16, 20);
	CHECK_EQ(px(5, 0) >> 16, 20);
	CHECK_EQ(px(4, 1) >> 16, 20);
	//killed pixels still count
	kill_below = 128;
	st_default();
	kill_below = 128;
	bp(BP_FOG0, fogf(1.0f));
	bp(BP_FOG0 + 3, 1 << 20 | 2 << 21);
	bp(BP_FOG_COLOR, 255 << 16);
	tri(V(0, 0, 0xFF, 32768), V(64, 0, 0x00, 16777216.0f + 32768), V(0, 64, 0xFF, 32768));
	CHECK_EQ(px(32, 0), 0);
	CHECK_EQ(px(31, 0) >> 16, 124);
	CHECK_EQ(px(30, 0) >> 16, 124);
	kill_below = 0;
}

//multisampling (rgb565_z16 , genmode bit 9) : sample k of a pixel at byte k of BP 1 + (x & 1) + 2 (y & 1) , x nibble
//0-3 , y 4-7 , 1/12 px from the pixel's corner , mirrored (12 - v) in an even coordinate (r4 aa on a wii) . samples
//(2 , 6) (10 , 6) (6 , 6) : odd x at 2/12 10/12 6/12 , even x at 10/12 2/12 6/12 . a right edge at x 4.5 (the
//center , out) : pixel 3 all 3 , pixel 4 sample 1 only , pixel 5 none ; aa off : the center
static void t_aa()
{
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	bp(BP_GENMODE, 1 << 4 | 1 << 9);
	for (u32 r = 0; r < 4; r++)
		bp(BP_AA_PATTERN + r, 0x666A62);
	rect(0, 0, 4.5, 4, 0xFF0000FF);
	for (u32 k = 0; k < 3; k++)
	{
		CHECK_EQ(ps(3, 1, k), 0xF800);
		CHECK_EQ(ps(4, 1, k), k == 1 ? 0xF800 : 0);
		CHECK_EQ(ps(5, 1, k), 0);
		CHECK_EQ(ps(4, 4, k), 0);
	}
	//the edge at 5.5 : odd pixel 5 , sample 0 (2/12)
	rect(0, 0, 5.5, 4, 0x00FF00FF);
	CHECK_EQ(ps(5, 2, 0), 0x07E0);
	CHECK_EQ(ps(5, 2, 1), 0);
	CHECK_EQ(ps(4, 2, 0), 0x07E0);
	st_default();
	bp(BP_PE_CTRL, SW_PF_RGB565);
	for (u32 r = 0; r < 4; r++)
		bp(BP_AA_PATTERN + r, 0x666A62);
	rect(0, 0, 4.5, 4, 0xFF0000FF);
	CHECK_EQ(ps(3, 1, 0), 0xF800);
	CHECK_EQ(ps(4, 1, 1), 0);
}

static int gx_raster_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_raster : sw backend not active , skipped\n");
		return 0;
	}
	t_fill_rule();
	t_scissor();
	t_tiles();
	t_persp();
	t_z();
	t_bbox();
	t_blend();
	t_dither();
	t_fog();
	t_aa();
	sw_shade_hook = 0;
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gx_raster, gx_raster_tests);
