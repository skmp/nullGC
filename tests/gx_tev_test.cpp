//tev : the combiner on hand built quads (no raster) , every color/alpha input , normal ops w/ bias/scale/clamp/sub ,
//all compare ops , konst selections , swap tables , register outputs + s11 range , alpha test w/ the 4 logic ops ,
//z texture , indirect texturing (formats , bias , static/dynamic matrices , scale , wrap , add prev , bump alpha) ;
//textures are a fake sampler that records the coordinates it gets , so the indirect math is checked exactly ;
//the cp hook keeping both the color and konst regs at bp 0xE0-0xE7
//expected values : the tev register layout from public gx register descriptions (yagcd) , the arithmetic is
//the integer model documented in src/gc/gx/tev/tev.cpp (operands chosen so it is exact where hw is known)
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gc_config.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/setup/fog.h"
#include "gc/gx/tev/tev.h"

//texels -> the quad's s17.7
#define TC(v) ((s32)((v) * (1 << GX_TC_FRAC)))
static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

//color inputs
enum
{
	CPREV,
	APREV,
	C0,
	A0,
	C1,
	A1,
	C2,
	A2,
	TEXC,
	TEXA,
	RASC,
	RASA,
	ONE,
	HALF,
	KONST,
	ZERO
};
//alpha inputs
enum
{
	XPREV,
	XA0,
	XA1,
	XA2,
	XTEX,
	XRAS,
	XKONST,
	XZERO
};
//dest , bias
enum
{
	DPREV,
	D0,
	D1,
	D2
};
#define B_ADD_HALF 1
#define B_SUB_HALF 2
#define B_CMP 3

static u32 cenv(u32 a, u32 b, u32 c, u32 d, u32 dest = DPREV, u32 bias = 0, u32 sub = 0, u32 clamp = 1, u32 scale = 0)
{
	return d | c << 4 | b << 8 | a << 12 | bias << 16 | sub << 18 | clamp << 19 | scale << 20 | dest << 22;
}
static u32 aenv(u32 a, u32 b, u32 c, u32 d, u32 dest = DPREV, u32 bias = 0, u32 sub = 0, u32 clamp = 1, u32 scale = 0, u32 rswap = 0, u32 tswap = 0)
{
	return rswap | tswap << 2 | d << 4 | c << 7 | b << 10 | a << 13 | bias << 16 | sub << 18 | clamp << 19 | scale << 20 | dest << 22;
}
//compare op 0-7 : (scale << 1) | sub
static u32 ccmp(u32 op, u32 a, u32 b, u32 c, u32 d, u32 clamp = 1)
{
	return cenv(a, b, c, d, DPREV, B_CMP, op & 1, clamp, op >> 1);
}
static u32 acmp(u32 op, u32 a, u32 b, u32 c, u32 d)
{
	return aenv(a, b, c, d, DPREV, B_CMP, op & 1, 1, op >> 1);
}

static gx_snap snap;
static tev_ctx* tc;
static gx_quad q;
static gx_quad_out o;

static void bp(u32 r, u32 v)
{
	snap.bp[r] = v & 0xFFFFFF;
	if ((r & 0xF8) == BP_TEV_REG_LO)
		snap.tevreg[(v >> 23) & 1][r & 7] = v & 0xFFFFFF;
	snap.seq++;
}
//reg (0 prev , 1-3 c0-c2) or konst 0-3 , s11 components
static void reg(u32 r, bool konst, s32 cr, s32 cg, s32 cb, s32 ca)
{
	u32 k = konst ? 1 << 23 : 0;
	bp(BP_TEV_REG_LO + r * 2, ((u32)cr & 0x7FF) | ((u32)ca & 0x7FF) << 12 | k);
	bp(BP_TEV_REG_HI + r * 2, ((u32)cb & 0x7FF) | ((u32)cg & 0x7FF) << 12 | k);
}
static void stages(u32 n, u32 nind = 0)
{
	bp(BP_GENMODE, (n - 1) << 10 | nind << 16 | 1 << 4);
}
//stage s : texmap , texcoord , texture enable , color channel (7 : zero)
static void order(u32 s, u32 map, u32 coord, u32 en, u32 chan)
{
	u32 r = BP_TEV_ORDER + s / 2, sh = (s & 1) * 12;
	u32 v = snap.bp[r] & ~(0xFFFu << sh);
	bp(r, v | (map | coord << 3 | en << 6 | chan << 7) << sh);
}
static void ksel(u32 s, u32 kc, u32 ka)
{
	u32 r = BP_TEV_KSEL + s / 2, sh = 4 + (s & 1) * 10;
	u32 v = snap.bp[r] & ~(0x3FFu << sh);
	bp(r, v | (kc | ka << 5) << sh);
}
//swap table t : output r g b a <- source components
static void swap(u32 t, u32 r, u32 g, u32 b, u32 a)
{
	bp(BP_TEV_KSEL + t * 2, (snap.bp[BP_TEV_KSEL + t * 2] & ~15u) | r | g << 2);
	bp(BP_TEV_KSEL + t * 2 + 1, (snap.bp[BP_TEV_KSEL + t * 2 + 1] & ~15u) | b | a << 2);
}
static void atest(u32 c0, u32 r0, u32 c1, u32 r1, u32 logic)
{
	bp(BP_ALPHA_TEST, r0 | r1 << 8 | c0 << 16 | c1 << 19 | logic << 22);
}

//fake textures : records the coords per map , map 7 (and ind maps) return ind_texel , others a texel
//made of the coordinate : r = s texel , g = t texel , b = s fraction , a = t fraction (low 8 bits each)
static s32 rec[8][4][2];
static u32 rec_n[8];
static u8 ind_texel[4][4];
static void fake_sample(const tex_ctx*, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	rec_n[map]++;
	memcpy(rec[map], st, sizeof(rec[map]));
	for (u32 p = 0; p < 4; p++)
	{
		if (!(mask & (1 << p)))
			continue;
		if (map >= 6)
		{
			memcpy(out[p], ind_texel[p], 4);
			continue;
		}
		out[p][0] = (u8)(st[p][0] >> GX_TC_FRAC);
		out[p][1] = (u8)(st[p][1] >> GX_TC_FRAC);
		out[p][2] = (u8)(st[p][0] & 127);
		out[p][3] = (u8)(st[p][1] & 127);
	}
}

//a clean state : 1 stage passing ras color 0 , identity swaps , alpha test always , regs 0
static void base()
{
	memset(&snap, 0, sizeof(snap));
	stages(1);
	for (u32 t = 0; t < 4; t++)
		swap(t, 0, 1, 2, 3);
	atest(7, 0, 7, 0, 0);
	order(0, 0, 0, 0, 0);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, RASC));
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XRAS));
	memset(&q, 0, sizeof(q));
	q.mask = 15;
	for (u32 p = 0; p < 4; p++)
	{
		q.z[p] = 0x123456;
		for (u32 c = 0; c < 4; c++)
		{
			q.clr[0][p][c] = (s32)(p * 10 + c);
			q.clr[1][p][c] = (s32)(200 + p * 10 + c);
		}
	}
	memset(rec_n, 0, sizeof(rec_n));
	memset(ind_texel, 0, sizeof(ind_texel));
}

static void run()
{
	tev_setup(tc, &snap);
	memset(&o, 0xCD, sizeof(o));
	tev_shade(tc, 0, &q, &o);
}

//pixel p color == r g b a (a < 0 : not checked)
static void px(int line, u32 p, u32 r, u32 g, u32 b, s32 a)
{
	u32 want[4] = { r, g, b, (u32)a };
	for (u32 c = 0; c < (a < 0 ? 3u : 4u); c++)
	{
		if (o.c[p][c] != want[c])
		{
			fails++;
			printf("FAIL %s:%d : pixel %u comp %u : got 0x%x want 0x%x\n", __FILE__, line, p, c, o.c[p][c], want[c]);
		}
	}
}
#define PX(p, r, g, b, a) px(__LINE__, p, r, g, b, a)
#define PXC(p, r, g, b) px(__LINE__, p, r, g, b, -1)

static void t_inputs()
{
	base();
	run();
	CHECK_EQ(o.mask, 15);
	for (u32 p = 0; p < 4; p++)
	{
		PX(p, p * 10, p * 10 + 1, p * 10 + 2, p * 10 + 3);
		CHECK_EQ(o.z[p], 0x123456);
	}
	//color 1 , the mask passes through , ras colors clamp to u8
	order(0, 0, 0, 0, 1);
	q.mask = 9;
	q.clr[1][3][0] = 300;
	q.clr[1][3][1] = -5;
	run();
	CHECK_EQ(o.mask, 9);
	PX(0, 200, 201, 202, 203);
	PX(3, 255, 0, 232, 233);
	//channel 7 : zero ; 2-4 read channel 0 (a wii)
	order(0, 0, 0, 0, 7);
	run();
	PX(0, 0, 0, 0, 0);
	for (u32 c = 2; c < 5; c++)
	{
		order(0, 0, 0, 0, c);
		run();
		PX(0, 0, 1, 2, 3);
	}

	//each color input as d (regs , their alphas , constants , konst)
	base();
	reg(0, false, 1, 2, 3, 4);
	reg(1, false, 11, 12, 13, 14);
	reg(2, false, 21, 22, 23, 24);
	reg(3, false, 31, 32, 33, 34);
	reg(0, true, 41, 42, 43, 44);
	ksel(0, 12, 28);
	const u32 want[16][3] = {
		{ 1, 2, 3 },
		{ 4, 4, 4 },
		{ 11, 12, 13 },
		{ 14, 14, 14 },
		{ 21, 22, 23 },
		{ 24, 24, 24 },
		{ 31, 32, 33 },
		{ 34, 34, 34 },
		{ 0, 0, 0 },//texc , no texture
		{ 0, 0, 0 },
		{ 0, 1, 2 },//ras pixel 0
		{ 3, 3, 3 },
		{ 255, 255, 255 },
		{ 128, 128, 128 },
		{ 41, 42, 43 },
		{ 0, 0, 0 },
	};
	for (u32 i = 0; i < 16; i++)
	{
		bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, i));
		run();
		CHECK_EQ(o.c[0][0], want[i][0]);
		CHECK_EQ(o.c[0][1], want[i][1]);
		CHECK_EQ(o.c[0][2], want[i][2]);
	}
	const u32 awant[8] = { 4, 14, 24, 34, 0, 3, 44, 0 };
	for (u32 i = 0; i < 8; i++)
	{
		bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, i));
		run();
		CHECK_EQ(o.c[0][3], awant[i]);
	}
	//the same inputs through a (c = 0) and b (c = ONE)
	for (u32 i = 0; i < 16; i++)
	{
		bp(BP_TEV_COLOR, cenv(i, ZERO, ZERO, ZERO));
		run();
		CHECK_EQ(o.c[0][1], want[i][1]);
		bp(BP_TEV_COLOR, cenv(ZERO, i, ONE, ZERO));
		run();
		CHECK_EQ(o.c[0][2], want[i][2]);
	}
	for (u32 i = 0; i < 8; i++)
	{
		bp(BP_TEV_ALPHA, aenv(XZERO, i, XKONST, XZERO));
		ksel(0, 12, 0);//konst alpha 1
		run();
		CHECK_EQ(o.c[0][3], i == 6 ? 255 : awant[i]);
		ksel(0, 12, 28);
	}
}

static void t_ops()
{
	base();
	reg(1, false, 100, 200, 0, 50);
	reg(2, false, 0, 200, 255, 60);
	reg(0, true, 0, 0, 255, 128);
	ksel(0, 12, 28);
	//lerp c0 -> c1 by konst : 0 , 255 (= b) , 128 (129/256)
	bp(BP_TEV_COLOR, cenv(C0, C1, KONST, ZERO));
	run();
	//r : 100*(256-0)/256 , g : 200 , b : c 255 -> b = 255
	PX(0, 100, 200, 255, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, ZERO));
	run();
	//b 255 * 129 = 32895 -> 128.5 -> 128 ; g 200 * 129 / 256 = 100.8 -> 101 (+ 128 >> 8)
	CHECK_EQ(o.c[0][1], 101);
	CHECK_EQ(o.c[0][2], 128);
	//d + bias , scale , clamp
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, DPREV, B_ADD_HALF));
	run();
	PX(0, 228, 255, 128, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, DPREV, B_SUB_HALF));
	run();
	PX(0, 0, 72, 0, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, DPREV, 0, 0, 1, 1));
	run();
	PX(0, 200, 255, 0, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, DPREV, 0, 0, 1, 2));
	run();
	PX(0, 255, 255, 0, 3);
	//halve : 100 -> 50 , 200 -> 100 , 101 -> 50.5 -> 50 (cut)
	reg(1, false, 100, 200, 101, 50);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, DPREV, 0, 0, 1, 3));
	run();
	PX(0, 50, 100, 50, 3);
	//halve cuts the lerp first , then the sum : (101 +- (200 * 129 >> 8)) >> 1 , lerp 100.8 -> 100
	reg(1, false, 101, 101, 101, 50);
	reg(2, false, 200, 200, 200, 60);
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, C0, DPREV, 0, 0, 1, 3));
	run();
	PX(0, 100, 100, 100, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, C0, DPREV, B_ADD_HALF, 1, 1, 3));
	run();
	//(101 + 128 - 100) >> 1 = 64
	PX(0, 64, 64, 64, 3);
	//* 2 : the lerp is rounded after the scale and the sign : -100.78 * 2 = -201.56 -> -202 , 202 - 202 = 0 ; 102 : 2
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, C0, DPREV, 0, 1, 1, 1));
	run();
	PX(0, 0, 0, 0, 3);
	reg(1, false, 102, 103, 104, 50);
	run();
	PX(0, 2, 4, 6, 3);
	//a tie : b 128 c 128 : 64.5 -> 65 , -64.5 -> -64
	reg(1, false, 100, 100, 100, 50);
	reg(2, false, 128, 128, 128, 60);
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, C0));
	run();
	PX(0, 165, 165, 165, 3);
	bp(BP_TEV_COLOR, cenv(ZERO, C1, HALF, C0, DPREV, 0, 1));
	run();
	PX(0, 36, 36, 36, 3);
	reg(1, false, 100, 200, 101, 50);
	reg(2, false, 0, 200, 255, 60);
	//subtract : d - b
	bp(BP_TEV_COLOR, cenv(ZERO, C1, ONE, C0, DPREV, 0, 1));
	run();
	PX(0, 100, 0, 0, 3);

	//no clamp : s11 values kept in a reg , read back as d (whole) and as a (low 8 bits)
	base();
	reg(1, false, 100, 200, 300 & 0x7FF, 0);
	stages(3);
	//stage 0 : c1 = (c0 + 0.5) * 2 unclamped : 456 , 656 , 856
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, D1, B_ADD_HALF, 0, 0, 1));
	//stage 1 : c2 = c1 * 4 : saturates at 1023
	bp(BP_TEV_COLOR + 2, cenv(ZERO, ZERO, ZERO, C1, D2, 0, 0, 0, 2));
	//stage 2 : prev = c1 (low 8 bits through a) + 0 ; c1 - c2 below
	bp(BP_TEV_COLOR + 4, cenv(C1, ZERO, ZERO, ZERO));
	order(1, 0, 0, 0, 7);
	order(2, 0, 0, 0, 7);
	run();
	//456 & 255 = 200 , 656 & 255 = 144 , 856 & 255 = 88
	PXC(0, 200, 144, 88);
	bp(BP_TEV_COLOR + 4, cenv(ZERO, ZERO, ZERO, C2, DPREV, B_SUB_HALF, 0, 0, 3));
	run();
	//(1023 - 128) >> 1 = 447 , not clamped : the output is the low 8 bits , 191
	PXC(0, 191, 191, 191);
	bp(BP_TEV_COLOR + 4, cenv(ZERO, ZERO, ZERO, C2, DPREV, B_SUB_HALF, 0, 1, 3));
	run();
	PXC(0, 255, 255, 255);
	//a negative one wraps too : 0 - 128 -> 128
	bp(BP_TEV_COLOR + 4, cenv(ZERO, ZERO, ZERO, ZERO, DPREV, B_SUB_HALF, 0, 0, 0));
	run();
	PXC(0, 128, 128, 128);
	//negative : c0 - c1 unclamped = -356 .. , then + 400 back in range
	reg(1, false, 100, 200, 300, 0);
	reg(2, false, 456, 556, 656, 0);
	reg(3, false, 0, 0, 0, 0);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, D2, 0, 0, 0, 0));//c2 = c0
	bp(BP_TEV_COLOR + 2, cenv(ZERO, C1, ONE, C2, D2, 0, 1, 0));//c2 -= c1 low 8 bits (200 , 44 , 144)
	bp(BP_TEV_COLOR + 4, cenv(ZERO, ZERO, ZERO, C2));
	run();
	//100 - 200 = -100 -> 0 ; 200 - 44 = 156 ; 300 - 144 = 156
	PXC(0, 0, 156, 156);

	//alpha unit : same model
	base();
	reg(1, false, 0, 0, 0, 100);
	reg(2, false, 0, 0, 0, 30);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XA0, DPREV, B_ADD_HALF, 0, 1, 3));
	run();
	CHECK_EQ(o.c[0][3], 114);
	bp(BP_TEV_ALPHA, aenv(XZERO, XA1, XKONST, XA0, DPREV, 0, 1, 1, 0));
	ksel(0, 0, 0);//konst alpha 1
	run();
	CHECK_EQ(o.c[0][3], 70);
	bp(BP_TEV_ALPHA, aenv(XA0, XZERO, XA1, XZERO, DPREV, 0, 0, 1, 1));
	run();
	//100 * (256 - 30) / 256 = 88.28 , * 2 = 176.56 -> 177
	CHECK_EQ(o.c[0][3], 177);
}

static void t_compare()
{
	base();
	//c0 = (10 , 20 , 30) , c1 = (10 , 21 , 29) : r equal , g:r greater in c1 , b:g:r greater in c0
	reg(1, false, 10, 20, 30, 50);
	reg(2, false, 10, 21, 29, 50);
	reg(3, false, 5, 6, 7, 8);
	reg(0, false, 100, 100, 100, 100);
	//r8 > , r8 == , gr16 > , gr16 == , bgr24 > , bgr24 == , rgb8 > , rgb8 ==
	//d = prev (100) , c = c2 (5 6 7)
	const u32 w[8][3] = {
		{ 100, 100, 100 },//10 > 10 no
		{ 105, 106, 107 },//10 == 10
		{ 100, 100, 100 },//20:10 > 21:10 no
		{ 100, 100, 100 },
		{ 105, 106, 107 },//30:20:10 > 29:21:10
		{ 100, 100, 100 },
		{ 100, 100, 107 },//per component : 10>10 , 20>21 , 30>29
		{ 105, 100, 100 },
	};
	for (u32 op = 0; op < 8; op++)
	{
		bp(BP_TEV_COLOR, ccmp(op, C0, C1, C2, CPREV));
		run();
		CHECK_EQ(o.c[0][0], w[op][0]);
		CHECK_EQ(o.c[0][1], w[op][1]);
		CHECK_EQ(o.c[0][2], w[op][2]);
	}
	//swapped operands
	const u32 w2[8] = { 100, 105, 105, 100, 100, 100, 0, 0 };
	for (u32 op = 0; op < 6; op++)
	{
		bp(BP_TEV_COLOR, ccmp(op, C1, C0, C2, CPREV));
		run();
		CHECK_EQ(o.c[0][0], w2[op]);
	}
	//clamp off : d + c over 255 kept , next stage halves it
	reg(0, false, 250, 250, 250, 250);
	stages(2);
	order(1, 0, 0, 0, 7);
	bp(BP_TEV_COLOR, ccmp(1, C0, C1, C2, CPREV, 0));
	bp(BP_TEV_COLOR + 2, cenv(ZERO, ZERO, ZERO, CPREV, DPREV, 0, 0, 1, 3));
	run();
	//255 , 256 , 257 -> >> 1 -> 127 , 128 , 128
	PXC(0, 127, 128, 128);

	//alpha : a8 compares (6 , 7) on alphas , the others on the color a / b (as above)
	base();
	reg(1, false, 10, 20, 30, 50);
	reg(2, false, 10, 21, 29, 50);
	reg(3, false, 5, 6, 7, 8);
	reg(0, false, 100, 100, 100, 100);
	bp(BP_TEV_COLOR, cenv(C0, C1, ZERO, ZERO));
	const u32 aw[8] = { 100, 108, 100, 100, 108, 100, 100, 108 };
	for (u32 op = 0; op < 8; op++)
	{
		bp(BP_TEV_ALPHA, acmp(op, XA0, XA1, XA2, XPREV));
		run();
		CHECK_EQ(o.c[0][3], aw[op]);
	}
	reg(2, false, 10, 21, 29, 49);
	bp(BP_TEV_ALPHA, acmp(6, XA0, XA1, XA2, XPREV));
	run();
	CHECK_EQ(o.c[0][3], 108);
	//compare uses the low 8 bits : 256 + 10 vs 10
	reg(1, false, 266, 20, 30, 50);
	bp(BP_TEV_COLOR, ccmp(1, C0, C1, C2, CPREV));
	run();
	CHECK_EQ(o.c[0][0], 105);
}

static void t_konst_swap()
{
	base();
	reg(0, true, 1, 2, 3, 4);
	reg(1, true, 11, 12, 13, 14);
	reg(2, true, 21, 22, 23, 24);
	reg(3, true, 31, 32, 33, 34);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, KONST));
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XKONST));
	//constants 1 , 7/8 .. 1/8
	const u32 kv[8] = { 255, 223, 191, 159, 128, 96, 64, 32 };
	for (u32 s = 0; s < 8; s++)
	{
		ksel(0, s, s);
		run();
		PX(0, kv[s], kv[s], kv[s], kv[s]);
	}
	for (u32 k = 0; k < 4; k++)
	{
		ksel(0, 12 + k, 16 + k);
		run();
		PX(0, k * 10 + 1, k * 10 + 2, k * 10 + 3, k * 10 + 1);
		ksel(0, 16 + k, 20 + k);
		run();
		PX(0, k * 10 + 1, k * 10 + 1, k * 10 + 1, k * 10 + 2);
		ksel(0, 20 + k, 24 + k);
		run();
		PX(0, k * 10 + 2, k * 10 + 2, k * 10 + 2, k * 10 + 3);
		ksel(0, 24 + k, 28 + k);
		run();
		PX(0, k * 10 + 3, k * 10 + 3, k * 10 + 3, k * 10 + 4);
		ksel(0, 28 + k, 28 + k);
		run();
		PX(0, k * 10 + 4, k * 10 + 4, k * 10 + 4, k * 10 + 4);
	}
	//konst for stage 1 from the odd half of the ksel reg
	stages(2);
	order(1, 0, 0, 0, 7);
	ksel(0, 0, 0);
	ksel(1, 13, 19);
	bp(BP_TEV_COLOR + 2, cenv(ZERO, ZERO, ZERO, KONST));
	bp(BP_TEV_ALPHA + 2, aenv(XZERO, XZERO, XZERO, XKONST));
	run();
	PX(0, 11, 12, 13, 31);
	//konst regs and color regs at the same address both stay
	reg(1, false, 77, 78, 79, 80);
	bp(BP_TEV_COLOR + 2, cenv(KONST, ZERO, ZERO, C0));
	run();
	PX(0, 88, 90, 92, 31);

	//swap tables on ras (rswap) and texture (tswap)
	base();
	tev_set_sampler(tc, fake_sample);
	swap(1, 2, 1, 0, 3);//bgra
	swap(2, 3, 3, 3, 0);//aaa r
	swap(3, 1, 1, 1, 1);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XRAS, DPREV, 0, 0, 1, 0, 1, 0));
	run();
	PX(1, 12, 11, 10, 13);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XRAS, DPREV, 0, 0, 1, 0, 2, 0));
	run();
	PX(1, 13, 13, 13, 10);
	//texture : texel (s , t , s frac , t frac) , tswap 3 = gggg
	order(0, 2, 1, 1, 0);
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[1][p][0] = TC(5.5f + (f32)p);
		q.tc[1][p][1] = TC(9.25f);
	}
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, TEXC));
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XTEX, DPREV, 0, 0, 1, 0, 0, 0));
	run();
	CHECK_EQ(rec_n[2], 1);
	CHECK_EQ(rec[2][2][0], 7 * 128 + 64);
	CHECK_EQ(rec[2][2][1], 9 * 128 + 32);
	PX(2, 7, 9, 64, 32);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XTEX, DPREV, 0, 0, 1, 0, 0, 3));
	run();
	PX(2, 9, 9, 9, 9);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, TEXA));
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XTEX, DPREV, 0, 0, 1, 0, 0, 2));
	run();
	PX(2, 7, 7, 7, 7);
	tev_set_sampler(tc, 0);
}

static void t_regs()
{
	//4 stages writing c0 , c1 , c2 and prev , each reading the one before
	base();
	stages(4);
	reg(0, false, 0, 0, 0, 0);
	reg(1, false, 1, 1, 1, 1);
	for (u32 s = 1; s < 4; s++)
		order(s, 0, 0, 0, 0);
	//c1 = c0 + ras , c2 = c1 + ras , prev = c2 + ras ; alpha the same into a1 , a2 , aprev
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, C0, D1));
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XA0, D1));
	bp(BP_TEV_COLOR + 2, cenv(ZERO, RASC, ONE, C1, D2));
	bp(BP_TEV_ALPHA + 2, aenv(XZERO, XRAS, XKONST, XA1, D2));
	bp(BP_TEV_COLOR + 4, cenv(ZERO, RASC, ONE, C2, DPREV));
	bp(BP_TEV_ALPHA + 4, aenv(XZERO, XRAS, XKONST, XA2, DPREV));
	bp(BP_TEV_COLOR + 6, cenv(ZERO, RASC, ONE, CPREV, DPREV));
	bp(BP_TEV_ALPHA + 6, aenv(XZERO, XRAS, XKONST, XPREV, DPREV));
	ksel(1, 0, 0);
	ksel(2, 0, 0);
	ksel(3, 0, 0);
	run();
	//pixel 3 : ras 30 31 32 33 , 1 + 3 * ras
	PX(3, 91, 94, 97, 100);
	PX(0, 1, 4, 7, 10);
	//the regs start over at every pixel and quad
	run();
	PX(3, 91, 94, 97, 100);
	//output : the last stage's dest , color and alpha separately
	bp(BP_TEV_COLOR + 6, cenv(ZERO, ZERO, ZERO, CPREV, D0));
	bp(BP_TEV_ALPHA + 6, aenv(XZERO, XZERO, XZERO, XA2, D2));
	run();
	PX(3, 61, 63, 65, 34);
	//16 stages , each adds ras alpha (pixel 1 : 13)
	base();
	stages(16);
	for (u32 s = 0; s < 16; s++)
	{
		order(s, 0, 0, 0, 0);
		ksel(s, 0, 0);
		bp(BP_TEV_COLOR + s * 2, cenv(ZERO, RASA, ONE, CPREV));
		bp(BP_TEV_ALPHA + s * 2, aenv(XZERO, XZERO, XZERO, XRAS));
	}
	run();
	PX(1, 208, 208, 208, 13);
	//15 stages
	stages(15);
	run();
	PX(1, 195, 195, 195, 13);
}

static void t_alpha_test()
{
	base();
	//pixel alphas 3 , 13 , 23 , 33
	const char* name[8] = { "never", "lt", "eq", "le", "gt", "ne", "ge", "always" };
	const u32 want[8] = { 0, 1, 2, 3, 12, 13, 14, 15 };
	for (u32 c = 0; c < 8; c++)
	{
		atest(c, 13, 7, 0, 0);
		run();
		if (o.mask != want[c])
			printf("alpha test %s\n", name[c]);
		CHECK_EQ(o.mask, want[c]);
	}
	//a > 3 and a < 33 : 13 , 23 ; or / xor / xnor
	atest(4, 3, 1, 33, 0);
	run();
	CHECK_EQ(o.mask, 6);
	atest(2, 3, 2, 33, 1);
	run();
	CHECK_EQ(o.mask, 9);
	atest(4, 3, 1, 33, 2);
	run();
	CHECK_EQ(o.mask, 9);
	atest(4, 3, 1, 33, 3);
	run();
	CHECK_EQ(o.mask, 6);
	//coverage stays a limit
	q.mask = 4;
	atest(7, 0, 7, 0, 0);
	run();
	CHECK_EQ(o.mask, 4);
	//the output's 8 bits are tested : 300 unclamped -> 44
	q.mask = 15;
	reg(1, false, 0, 0, 0, 300);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XA0, DPREV, 0, 0, 0, 0));
	atest(2, 44, 0, 0, 1);
	run();
	CHECK_EQ(o.mask, 15);
	CHECK_EQ(o.c[0][3], 44);
	bp(BP_TEV_ALPHA, aenv(XZERO, XZERO, XZERO, XA0, DPREV, 0, 0, 1, 0));
	atest(2, 255, 0, 0, 1);
	run();
	CHECK_EQ(o.mask, 15);
}

static void t_ztex()
{
	base();
	tev_set_sampler(tc, fake_sample);
	order(0, 1, 0, 1, 0);
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[0][p][0] = TC(2.0f + (f32)p);//r = 2 + p
		q.tc[0][p][1] = TC(100.0f);//g = 100
		q.tc[0][p][1] += 64 + (s32)p;//a = 64 + p
		q.tc[0][p][0] += 32;//b = 32
	}
	//z8 (a) replace , bias 0x10
	bp(BP_ZTEX0, 0x10);
	bp(BP_ZTEX1, 0 | 2 << 2);
	run();
	CHECK_EQ(o.z[1], 0x51);
	//z16 (a:r) add
	bp(BP_ZTEX1, 1 | 1 << 2);
	run();
	CHECK_EQ(o.z[1], 0x123456 + 0x4103 + 0x10);
	//op 3 : add (a wii)
	bp(BP_ZTEX1, 1 | 3 << 2);
	run();
	CHECK_EQ(o.z[1], 0x123456 + 0x4103 + 0x10);
	//z24 (r:g:b) replace , 24 bit wrap w/ the bias
	bp(BP_ZTEX0, 0xFFFFFF);
	bp(BP_ZTEX1, 2 | 2 << 2);
	run();
	CHECK_EQ(o.z[2], 0x046420 - 1);
	//the fog's z : the smallest texel of the covered pixels (64 + p) , add : + the center's floor , the alpha test
	//doesn't count ; off : setup/fog.h's
	for (u32 i = 0; i < 6; i++)
		q.zf[i] = 0x1000 * (i + 1);
	bp(BP_ZTEX0, 0);
	bp(BP_ZTEX1, 0 | 2 << 2);
	q.mask = 12;
	atest(0, 0, 0, 0, 0);
	run();
	CHECK_EQ(o.mask, 0);
	CHECK_EQ(o.zf, 0x42);
	bp(BP_ZTEX1, 0 | 1 << 2);
	run();
	CHECK_EQ(o.zf, 0x6042);
	//the sums wrap before the smallest is picked : 0xFFFFFD + p , pixel 3's is 0
	q.zf[GX_FZ_FLOOR] = 0xFFFFBD;
	q.mask = 15;
	run();
	CHECK_EQ(o.zf, 0);
	q.mask = 7;
	run();
	CHECK_EQ(o.zf, 0xFFFFFD);
	q.mask = 12;
	q.zf[GX_FZ_FLOOR] = 0x6000;
	bp(BP_ZTEX1, 0);
	run();
	CHECK_EQ(o.zf, 0x3000);
	q.mask = 15;
	atest(7, 0, 7, 0, 0);
	run();
	CHECK_EQ(o.zf, 0x5000);
	//off
	bp(BP_ZTEX1, 2);
	run();
	CHECK_EQ(o.z[2], 0x123456);
	tev_set_sampler(tc, 0);
}

//indirect matrix m : 2x3 s1.10 entries + 6 bit scale e (offset * 2^(e-17))
static void ind_mtx(u32 m, const s32 v[2][3], u32 e)
{
	for (u32 c = 0; c < 3; c++)
		bp(BP_IND_MTX + m * 3 + c, ((u32)v[0][c] & 0x7FF) | ((u32)v[1][c] & 0x7FF) << 11 | ((e >> (c * 2)) & 3) << 22);
}
//ind cmd for tev stage s
static u32 icmd(u32 bt, u32 fmt, u32 bias, u32 bs, u32 mid, u32 sw, u32 tw, u32 addprev)
{
	return bt | fmt << 2 | bias << 4 | bs << 7 | mid << 9 | sw << 13 | tw << 16 | addprev << 20;
}

static void t_indirect()
{
	base();
	tev_set_sampler(tc, fake_sample);
	//ind stage 0 : map 7 , texcoord 2 , scale s / 2 , t / 4 ; ind stage 1 : map 6 , texcoord 3
	stages(1, 2);
	bp(BP_IND_REF, 7 | 2 << 3 | 6 << 6 | 3 << 9);
	bp(BP_IND_SCALE0, 1 | 2 << 4);
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[2][p][0] = TC(10.0f + (f32)p);
		q.tc[2][p][1] = TC(-10.0f);
		q.tc[3][p][0] = TC(1.0f);
		q.tc[3][p][1] = TC(1.0f);
		q.tc[0][p][0] = TC(20.5f + (f32)p);
		q.tc[0][p][1] = TC(3.0f);
		//ind texel : r (unused) , g = u , b = t , a = s
		ind_texel[p][0] = 0xFF;
		ind_texel[p][1] = 0x80;
		ind_texel[p][2] = (u8)(0x80 - p);
		ind_texel[p][3] = (u8)(0x80 + 2 * p);
	}
	order(0, 0, 0, 1, 0);
	bp(BP_TEV_COLOR, cenv(ZERO, ZERO, ZERO, TEXC));
	//direct : no offset
	run();
	CHECK_EQ(rec_n[7], 1);
	CHECK_EQ(rec_n[6], 1);
	CHECK_EQ(rec[7][1][0], (11 * 128) >> 1);
	CHECK_EQ(rec[7][1][1], (-10 * 128) >> 2);
	CHECK_EQ(rec[0][3][0], 23 * 128 + 64);
	CHECK_EQ(rec[0][3][1], 3 * 128);

	//identity (0.5 * 2^(18-17)) , 8 bit , bias s t : s + 2p texels , t - p texels
	const s32 id[2][3] = { { 512, 0, 0 }, { 0, 512, 0 } };
	ind_mtx(0, id, 18);
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 1, 0, 0, 0));
	run();
	for (u32 p = 0; p < 4; p++)
	{
		CHECK_EQ(rec[0][p][0], (s32)((20 + p) * 128 + 64 + 2 * p * 128));
		CHECK_EQ(rec[0][p][1], (s32)(3 * 128 - p * 128));
	}
	//a quad w/ one covered pixel : the others' offsets come from their own ind texels too (the lod needs them)
	q.mask = 1;
	run();
	for (u32 p = 0; p < 4; p++)
	{
		CHECK_EQ(rec[0][p][0], (s32)((20 + p) * 128 + 64 + 2 * p * 128));
		CHECK_EQ(rec[0][p][1], (s32)(3 * 128 - p * 128));
	}
	q.mask = 15;
	//the other ind stage , u into t through column 2 , scale 2^-3 : u - 128 = 0 , s * 0.5
	const s32 m1[2][3] = { { 512, 0, 0 }, { 0, 0, 1023 } };
	ind_mtx(1, m1, 14);
	bp(BP_IND_CMD, icmd(1, 0, 7, 0, 2, 0, 0, 0));
	run();
	//s : 2p * 0.5 * 2^-3 texels = p * 16 / 128 -> p * 16 fixed units , t : 0
	for (u32 p = 0; p < 4; p++)
	{
		CHECK_EQ(rec[0][p][0], (s32)((20 + p) * 128 + 64 + p * 16));
		CHECK_EQ(rec[0][p][1], 3 * 128);
	}
	//negative entries , no bias (offsets 0x80+2p) , big scale exp : -1 * 0.5 * 130 * 2^(20-17) texels
	const s32 m2[2][3] = { { -512, 0, 0 }, { 0, 0, 0 } };
	ind_mtx(2, m2, 20);
	bp(BP_IND_CMD, icmd(0, 0, 0, 0, 3, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][1][0], 21 * 128 + 64 - 130 * 4 * 128);
	//formats : 5 bit is the top 5 bits (0x82 -> 16) , + 1 bias
	bp(BP_IND_CMD, icmd(0, 1, 1, 0, 1, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][1][0], 21 * 128 + 64 + 17 * 128);
	//4 bit : 0x84 -> 8 , 3 bit : 0x86 -> 4
	bp(BP_IND_CMD, icmd(0, 2, 0, 0, 1, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][2][0], 22 * 128 + 64 + 8 * 128);
	bp(BP_IND_CMD, icmd(0, 3, 0, 0, 1, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][3][0], 23 * 128 + 64 + 4 * 128);
	//the exponent is 5 bits : e 34 works as 2 , 512 * 255 * 2^(2 - 20) , floor : 0 , and -1 for a negative sum
	const s32 m3[2][3] = { { 512, 0, 0 }, { -512, 0, 0 } };
	ind_mtx(2, m3, 34);
	bp(BP_IND_CMD, icmd(0, 0, 0, 0, 3, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][3][0], 23 * 128 + 64);
	CHECK_EQ(rec[0][3][1], 3 * 128 - 1);

	//wrap 16 on s , 0 on t , then the offset
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 1, 5, 6, 0));
	run();
	for (u32 p = 0; p < 4; p++)
	{
		CHECK_EQ(rec[0][p][0], (s32)((4 + p) * 128 + 64 + 2 * p * 128));
		CHECK_EQ(rec[0][p][1], -(s32)p * 128);
	}
	//wrap 256 of a negative coord : -10 -> 246
	for (u32 p = 0; p < 4; p++)
		q.tc[0][p][0] = TC(-10.0f);
	bp(BP_IND_CMD, icmd(0, 0, 0, 0, 0, 1, 0, 0));
	run();
	CHECK_EQ(rec[0][0][0], 246 * 128);
	//no matrix : wrap only , bias ignored
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 0, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][0][0], -10 * 128);
	//every wrap size on s and t : 499 = 0x1F3 leaves a different remainder for each
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[0][p][0] = TC(499.0f);
		q.tc[0][p][1] = TC(499.0f);
	}
	for (u32 w = 1; w <= 5; w++)
	{
		bp(BP_IND_CMD, icmd(0, 0, 0, 0, 0, w, w, 0));
		run();
		CHECK_EQ(rec[0][0][0], (s32)(499 % (512 >> w)) * 128);
		CHECK_EQ(rec[0][0][1], (s32)(499 % (512 >> w)) * 128);
	}

	//dynamic s matrix (mid 5 , scale of matrix 0 , e 18 -> * 2) : (tc.s , tc.t) * s offset / 256 * 2
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[0][p][0] = TC(8.0f);
		q.tc[0][p][1] = TC(-4.0f);
	}
	bp(BP_IND_CMD, icmd(0, 0, 1, 0, 5, 0, 0, 0));
	run();
	//pixel 1 : s offset 2 : 8 + 8 * 2 / 256 * 2 = 8.125 , -4 - 0.0625
	CHECK_EQ(rec[0][1][0], 8 * 128 + 16);
	CHECK_EQ(rec[0][1][1], -4 * 128 - 8);
	//dynamic t (mid 9) : t offset - p
	bp(BP_IND_CMD, icmd(0, 0, 2, 0, 9, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][2][0], 8 * 128 - 16);
	CHECK_EQ(rec[0][2][1], -4 * 128 + 8);
	//the coordinate is cut to s8.2 (11 bits) : 8.1875 -> 8 , 520.25 -> 8.25 , -4.0625 -> -4.25 ; 8 bit s offset 0x82 ,
	//e 20 : * offset * 4 / 128 units a quarter texel
	ind_mtx(0, id, 20);
	q.tc[0][1][0] = 8 * 128 + 24;
	q.tc[0][1][1] = -4 * 128 - 8;
	bp(BP_IND_CMD, icmd(0, 0, 0, 0, 5, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][1][0], 8 * 128 + 24 + 32 * 0x82);
	CHECK_EQ(rec[0][1][1], -4 * 128 - 8 - 17 * 0x82);
	q.tc[0][1][0] = 520 * 128 + 32;
	run();
	CHECK_EQ(rec[0][1][0], 520 * 128 + 32 + 33 * 0x82);
	q.tc[0][1][0] = TC(8.0f);
	q.tc[0][1][1] = TC(-4.0f);
	ind_mtx(0, id, 18);
	//reserved matrix ids : no offset
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 4, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][2][0], 8 * 128);
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 13, 0, 0, 0));
	run();
	CHECK_EQ(rec[0][2][0], 8 * 128);

	//add prev : stage 0 coord 0 , stage 1 wraps its coord to 0 and adds stage 0's result + its offset
	stages(2, 2);
	order(1, 3, 1, 1, 0);
	ksel(1, 0, 0);
	for (u32 p = 0; p < 4; p++)
	{
		q.tc[1][p][0] = TC(50.0f);
		q.tc[1][p][1] = TC(60.0f);
	}
	bp(BP_IND_CMD, icmd(0, 0, 3, 0, 1, 0, 0, 0));
	bp(BP_IND_CMD + 1, icmd(0, 0, 3, 0, 1, 6, 6, 1));
	bp(BP_TEV_COLOR + 2, cenv(ZERO, ZERO, ZERO, TEXC));
	run();
	CHECK_EQ(rec_n[3], 1);
	//stage 0 : (8 + 2 , -4 - 1) at pixel 1 , stage 1 : that + (2 , -1)
	CHECK_EQ(rec[0][1][0], 10 * 128);
	CHECK_EQ(rec[3][1][0], 12 * 128);
	CHECK_EQ(rec[3][1][1], -6 * 128);
	//without add prev stage 1 is just its offset
	bp(BP_IND_CMD + 1, icmd(0, 0, 3, 0, 1, 6, 6, 0));
	run();
	CHECK_EQ(rec[3][1][0], 2 * 128);
	//an ind stage beyond the count reads 0 : offsets -128 w/ bias
	bp(BP_IND_CMD + 1, icmd(2, 0, 1, 0, 1, 6, 6, 0));
	run();
	CHECK_EQ(rec[3][1][0], -128 * 128);

	//bump alpha : ras channel 5 (bump) / 6 (normalized) , 8 bit format : top 5 bits of the selected comp
	base();
	tev_set_sampler(tc, fake_sample);
	stages(1, 1);
	bp(BP_IND_REF, 7);
	for (u32 p = 0; p < 4; p++)
	{
		ind_texel[p][1] = 0x5F;//u
		ind_texel[p][2] = 0xA7;//t
		ind_texel[p][3] = 0x3C;//s
	}
	order(0, 0, 0, 0, 5);
	bp(BP_IND_CMD, icmd(0, 0, 0, 1, 0, 0, 0, 0));
	run();
	PX(0, 0x38, 0x38, 0x38, 0x38);
	bp(BP_IND_CMD, icmd(0, 0, 0, 2, 0, 0, 0, 0));
	run();
	PX(0, 0xA0, 0xA0, 0xA0, 0xA0);
	order(0, 0, 0, 0, 6);
	run();
	PX(0, 0xA5, 0xA5, 0xA5, 0xA5);
	//the bits the offset leaves , at the top : 5 bit : low 3 (u 0x5F -> 0xE0) , 4 bit : low 4 (t 0xA7 -> 0x70) , 3 bit :
	//low 5 (s 0x3C -> 0xE0)
	bp(BP_IND_CMD, icmd(0, 1, 0, 3, 0, 0, 0, 0));
	run();
	PX(0, 0xE7, 0xE7, 0xE7, 0xE7);
	order(0, 0, 0, 0, 5);
	bp(BP_IND_CMD, icmd(0, 2, 0, 2, 0, 0, 0, 0));
	run();
	PX(0, 0x70, 0x70, 0x70, 0x70);
	bp(BP_IND_CMD, icmd(0, 3, 0, 1, 0, 0, 0, 0));
	run();
	PX(0, 0xE0, 0xE0, 0xE0, 0xE0);
	//bs 0 : no bump alpha
	bp(BP_IND_CMD, icmd(0, 3, 0, 0, 0, 0, 0, 0));
	run();
	PX(0, 0, 0, 0, 0);
	tev_set_sampler(tc, 0);
}

//through the cp : the color and konst regs at one address both reach the snapshot
static void t_cp_hook()
{
	gxt_mode(true);
	gxt_bp(BP_TEV_REG_LO + 2, 0x800000 | 0x07B | 0x044 << 12);
	gxt_bp(BP_TEV_REG_LO + 2, 0x000000 | 0x011 | 0x022 << 12);
	gxt_bp(BP_TEV_REG_HI + 6, 0x800000 | 0x0FF);
	gxt_flush();
	CHECK_EQ(gx_bp.tevreg[1][2], 0x80007B | 0x044 << 12);
	CHECK_EQ(gx_bp.tevreg[0][2], 0x011 | 0x022 << 12);
	CHECK_EQ(gx_bp.tevreg[1][7], 0x8000FF);
	CHECK_EQ(gx_bp.bp[BP_TEV_REG_LO + 2], 0x011 | 0x022 << 12);
	//masked write (bp 0xFE) : the merged value
	gxt_bp(BP_MASK, 0x000FFF);
	gxt_bp(BP_TEV_REG_LO + 2, 0x000033);
	gxt_flush();
	CHECK_EQ(gx_bp.tevreg[0][2], 0x033 | 0x022 << 12);
	gc_cfg.gx_inline = false;
	gc_reset(0x80003100);
	CHECK_EQ(gx_bp.tevreg[1][2], 0);
}

static int gx_tev_tests()
{
	fails = 0;
	tc = tev_create();
	t_inputs();
	t_ops();
	t_compare();
	t_konst_swap();
	t_regs();
	t_alpha_test();
	t_ztex();
	t_indirect();
	tev_destroy(tc);
	t_cp_hook();
	return fails;
}
UNIT_TEST(gx_tev, gx_tev_tests);
