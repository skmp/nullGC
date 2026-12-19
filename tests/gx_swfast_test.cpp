//gx sw renderer fast paths (sw/sw_raster.cpp , sw_pe.cpp , sw_copy.cpp , the unused sample skip of tev/) against
//the generic path (sw_generic , --gx-sw-generic) : random states and prims drawn twice from the same efb , then
//random efb copies twice from the same efb , efb (color + z) and copy output must match bit for bit
//states : every efb format , z off / modes / update / early , blending , subtract (no effect) , logic ops , dither , dst alpha ,
//update masks , field masks , fog , scissor + offset , 0-2 colors / texcoords , 1-3 tev stages (random inputs ,
//ops , konst , swaps , regs) w/ 1x1 / 4x4 / bad maps , z texture , alpha test , sometimes an indirect stage
//prims : constant colors / z or not (the constant shading spans and quads) , big
//rects (full tiles , diagonal tiles) , small and thin triangles , both windings , perspective w
//copies : xfb (y scale , gamma , filter , clamps) , every texture format , half size , intensity , z source , clear
//then the texture cache the fast paths leave (t_stale) , the deferred parallel rasterization (--gx-sw-threads)
//against the serial path (t_par , t_stale , t_sampler)
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/mem/gmem.h"

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define TEX 0x00600000//maps : 1x1 rgba8 , 4x4 rgba8 , 1x1 i8
#define DST 0x00700000
#define DST_MAX 0x00400000

static gx_snap S;
static u32 seqc = 0x60000000;

static void bp(u32 r, u32 v)
{
	S.bp[r] = v & 0xFFFFFF;
	S.seq = ++seqc;
}

static u32 rs = 0x2468ACE1;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}
//0 .. n-1
static u32 rn(u32 n)
{
	return rnd() % n;
}
static bool rb(u32 pct)
{
	return rn(100) < pct;
}
static f32 rf(f32 lo, f32 hi)
{
	return lo + (hi - lo) * (f32)(rnd() & 0xFFFFFF) / (f32)0x1000000;
}

static void map(u32 n, u32 fmt, u32 w, u32 h, u32 pa)
{
	bp(BP_TX(BP_TX_MODE0, n), rnd() & 0x1FFFFF);
	bp(BP_TX(BP_TX_MODE1, n), rnd() & 0xFFFF);
	bp(BP_TX(BP_TX_IMAGE0, n), (w - 1) | (h - 1) << 10 | fmt << 20);
	bp(BP_TX(BP_TX_IMAGE1, n), 0);
	bp(BP_TX(BP_TX_IMAGE2, n), 0);
	bp(BP_TX(BP_TX_IMAGE3, n), pa >> 5);
}

//a stage input selection , ras / konst / regs mostly , textures sometimes
static u32 cin()
{
	static const u8 c[] = { 15, 10, 11, 14, 12, 13, 2, 3, 0, 8, 9 };
	return c[rn(rb(70) ? 9 : 11)];
}
static u32 ain()
{
	static const u8 a[] = { 7, 5, 6, 1, 0, 4 };
	return a[rn(rb(70) ? 5 : 6)];
}

static u32 lclamp(s32 y);
//additive blend (one , one)
#define BLEND_ADD (0x18 | 1 | 1 << 8 | 1 << 5)

//the scissor window (efb pixels) , prims go around it
static s32 wx0, wy0, wx1, wy1;
static u32 ey0, ey1;//its efb lines

static void state()
{
	memset(&S, 0, sizeof(S));
	u32 ntex = rn(3), ncol = rn(3), nst = rn(3), nind = rb(10) ? 1 : 0;
	bp(BP_GENMODE, ntex | ncol << 4 | nst << 10 | nind << 16);
	u32 ofs = rb(80) ? 171 : 171 - rn(40);
	bp(BP_SCISSOR_OFS, ofs | ofs << 10);
	//mostly a window (time : the generic path is slow) , tile aligned or not
	s32 o = (s32)ofs * 2 - 342;
	if (rb(1))
	{
		wx0 = wy0 = 0;
		wx1 = 639;
		wy1 = 527;
	}
	else
	{
		wx0 = (s32)rn(560) & (rb(30) ? ~31 : ~0);
		wy0 = (s32)rn(440) & (rb(30) ? ~31 : ~0);
		wx1 = wx0 + (s32)rn(160);
		wy1 = wy0 + (s32)rn(120);
	}
	ey0 = lclamp(wy0);
	ey1 = lclamp(wy1);
	//su = efb + the offset (+342 in the regs)
	bp(BP_SCISSOR_TL, (u32)(wy0 + 342 + o) | (u32)(wx0 + 342 + o) << 12);
	bp(BP_SCISSOR_BR, (u32)(wy1 + 342 + o) | (u32)(wx1 + 342 + o) << 12);
	wx0 += o;
	wx1 += o;
	wy0 += o;
	wy1 += o;
	bp(BP_ZMODE, rb(30) ? 0 : rnd() & 31);
	bp(BP_PE_CTRL, rn(4) | (rb(50) ? 1 << 6 : 0));
	u32 bl = 0x18;
	if (rb(30))
		bl = (rnd() & 0xFFE7) | (rb(80) ? 0x18 : rnd() & 0x18);
	else if (rb(30))
		bl = (rb(80) ? 0x18 : rnd() & 0x18) | (rb(50) ? 4 : 0);
	bp(BP_BLEND, bl);
	bp(BP_CONST_ALPHA, rb(30) ? 0x100 | rn(256) : 0);
	bp(BP_FIELD_MASK, rb(80) ? 3 : 1 + rn(2));
	if (rb(25))
	{
		bp(BP_FOG0, rnd() & 0xFFFFF);
		bp(BP_FOG0 + 1, rnd() & 0xFFFFFF);
		bp(BP_FOG0 + 2, rn(32));
		bp(BP_FOG0 + 3, (rnd() & 0x1FFFFF) | (1 + rn(7)) << 21);
		if (rb(60))
		{
			//a ramp over all of z , so each quad's z and K show
			bp(BP_FOG0, 127 << 11 | rn(2048));
			bp(BP_FOG0 + 3, rnd() % (125 << 11) | 1 << 20 | (1 + rn(7)) << 21);
		}
		bp(BP_FOG_RANGE, rnd() & 0x7FF);
		for (u32 i = 0; i < 5; i++)
			bp(BP_FOG_RANGE_K + i, rnd() & 0xFFFFFF);
		bp(BP_FOG_COLOR, rnd() & 0xFFFFFF);
	}
	for (u32 i = 0; i < 16; i++)
		bp(BP_TC_SCALE + i, rn(16));
	//map 0 1x1 , 1 4x4 , 2 1x1 i8 , 3 a bad format
	map(0, TF_RGBA8, 1, 1, TEX);
	map(1, TF_RGBA8, 4, 4, TEX + 0x100);
	map(2, TF_I8, 1, 1, TEX + 0x200);
	map(3, 7, 1, 1, TEX);
	for (u32 s = 0; s <= nst; s++)
	{
		u32 cs = cin() | cin() << 4 | cin() << 8 | cin() << 12;
		u32 as = ain() << 4 | ain() << 7 | ain() << 10 | ain() << 13;
		bp(BP_TEV_COLOR + s * 2, cs | (rnd() & 0xFF0000));
		bp(BP_TEV_ALPHA + s * 2, as | (rnd() & 0xFF000F));
		//w/o ind stages the offsets are the bias , wrap / add prev work alike
		if (rb(nind ? 50 : 40))
			bp(BP_IND_CMD + s, (rnd() & 0xFFFFF) | (rb(60) ? 1 << 20 : 0));
	}
	for (u32 i = 0; i < 2; i++)
	{
		static const u8 ch[] = { 0, 1, 7, 5, 6 };
		u32 o = 0;
		for (u32 k = 0; k < 2; k++)
		{
			u32 m = rb(50) ? 0 : rn(4);
			o |= (m | rn(2) << 3 | (rb(50) ? 1u : 0u) << 6 | (u32)ch[rn(5)] << 7) << (k * 12);
		}
		bp(BP_TEV_ORDER + i, o);
	}
	for (u32 i = 0; i < 8; i++)
	{
		bp(BP_TEV_KSEL + i, rnd() & 0xFFFFFF);
		S.tevreg[0][i] = rnd() & 0xFFFFFF;
		S.tevreg[1][i] = rnd() & 0xFFFFFF;
	}
	bp(BP_ALPHA_TEST, rb(70) ? 7 << 16 | 7 << 19 : rnd() & 0xFFFFFF);
	bp(BP_ZTEX0, rnd() & 0xFFFFFF);
	bp(BP_ZTEX1, rb(50) ? 0 : rn(16));
	if (nind)
	{
		bp(BP_IND_REF, rnd() & 0xFFFFFF);
		bp(BP_IND_SCALE0, rnd() & 0xFFFF);
		for (u32 i = 0; i < 9; i++)
			bp(BP_IND_MTX + i, rnd() & 0xFFFFFF);
	}
	bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
	bp(BP_COPY_FILTER1, 21);
}

//integers mostly , halves (rounding) , out of range
//fixed cases on top of state() (k 1 , 2) , the rest random
//1 : add prev from a stage whose texels are unused (its coordinates still count , tev_deps tc)
//2 : constant shading w/ a 1x1 map , early z , z texture replace , fog (the tev's z , not the rasterized one)
static void state_case(u32 k)
{
	if (k == 1)
	{
		bp(BP_GENMODE, 2 | 1 << 4 | 1 << 10);
		bp(BP_TEV_ORDER, (1 | 1 << 3 | 1 << 6) | (1 | 0 << 3 | 1 << 6) << 12);
		bp(BP_TEV_COLOR, 10 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19);//rasc
		bp(BP_TEV_ALPHA, 5 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19);//rasa
		bp(BP_TEV_COLOR + 2, 8 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19);//texc
		bp(BP_TEV_ALPHA + 2, 4 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19);//texa
		bp(BP_IND_CMD, 0);
		bp(BP_IND_CMD + 1, 1 << 20);
		bp(BP_ZTEX1, 0);
		bp(BP_TC_SCALE, 3);
		bp(BP_TC_SCALE + 1, 3);
		bp(BP_TC_SCALE + 2, 3);
		bp(BP_TC_SCALE + 3, 3);
	}
	else if (k == 2)
	{
		bp(BP_GENMODE, 1 | 1 << 4);
		bp(BP_TEV_ORDER, 0 | 0 << 3 | 1 << 6);
		bp(BP_TEV_COLOR, 15 | 8 << 4 | 10 << 8 | 15 << 12 | 1 << 19);//lerp(0 , rasc , texc)
		bp(BP_TEV_ALPHA, 4 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19);
		bp(BP_IND_CMD, 0);
		bp(BP_ZTEX1, 2 << 2 | rn(3));
		bp(BP_PE_CTRL, rn(3) | 1 << 6);
		bp(BP_ZMODE, 1 | (rnd() & 0x1E));
		bp(BP_FOG0, rnd() & 0xFFFFF);
		bp(BP_FOG0 + 1, rnd() & 0xFFFFFF);
		bp(BP_FOG0 + 2, rn(32));
		bp(BP_FOG0 + 3, (rnd() & 0x1FFFFF) | (2 + rn(6)) << 21);
	}
	if (k)
	{
		bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
		bp(BP_BLEND, 0x18);
	}
}

static f32 cv()
{
	return rb(10) ? rf(-40, 300) : rb(20) ? (f32)rn(256) + 0.5f
	                                      : (f32)rn(256);
}

static gx_svtx V(f64 x, f64 y)
{
	gx_svtx v;
	memset(&v, 0, sizeof(v));
	v.x = (s32)((x + 342) * 12);
	v.y = (s32)((y + 342) * 12);
	v.z = rf(-1000, 16778000);
	v.w = 1;
	for (u32 c = 0; c < 2; c++)
		for (u32 j = 0; j < 4; j++)
			v.clr[c][j] = cv();
	for (u32 t = 0; t < 8; t++)
	{
		v.tex[t][0] = rf(-3, 3);
		v.tex[t][1] = rf(-3, 3);
		v.tex[t][2] = rb(70) ? 1 : rf(0.2f, 3);
	}
	return v;
}

//vertex 0's colors / z on the others
static void flat(gx_tri* t, bool col, bool z)
{
	for (u32 k = 1; k < 3; k++)
	{
		if (col)
			memcpy(t->v[k].clr, t->v[0].clr, sizeof(t->v[0].clr));
		if (z)
			t->v[k].z = t->v[0].z;
	}
}

static u32 prims(gx_tri* t)
{
	u32 n = 0;
	u32 np = 1 + rn(6);
	for (u32 i = 0; i < np; i++)
	{
		bool col = rb(60), z = rb(60), persp = rb(20);
		if (rb(35))
		{
			//a rect as 2 triangles (the opengx clear : the whole efb)
			f64 x0 = rb(40) ? -1 : rf((f32)wx0 - 40, (f32)wx1), y0 = rb(40) ? -1 : rf((f32)wy0 - 40, (f32)wy1);
			f64 x1 = rb(40) ? 641 : x0 + rf(1, 200), y1 = rb(40) ? 529 : y0 + rf(1, 200);
			gx_svtx a = V(x0, y0), b = V(x1, y0), c = V(x1, y1), d = V(x0, y1);
			t[n].v[0] = a;
			t[n].v[1] = b;
			t[n].v[2] = c;
			t[n + 1].v[0] = a;
			t[n + 1].v[1] = c;
			t[n + 1].v[2] = d;
			for (u32 k = 0; k < 2; k++)
			{
				t[n + k].flags = 0;
				flat(&t[n + k], col, z);
				if (col)
					memcpy(t[n + k].v[0].clr, a.clr, sizeof(a.clr));
				if (z)
					t[n + k].v[0].z = t[n + k].v[1].z = t[n + k].v[2].z = a.z;
			}
			n += 2;
			continue;
		}
		f64 cx = rf((f32)wx0 - 20, (f32)wx1 + 20), cy = rf((f32)wy0 - 20, (f32)wy1 + 20), r = rb(30) ? rf(1, 8) : rf(8, 300);
		//slivers : an edge w/in a few pixels of horizontal (small steps per pixel , the span bounds' rounding)
		bool sl = rb(20);
		for (u32 k = 0; k < 3; k++)
		{
			t[n].v[k] = V(cx + rf((f32)-r, (f32)r), cy + (sl && k ? rf(-2, 2) : rf((f32)-r, (f32)r)));
			if (persp)
				t[n].v[k].w = rf(0.1f, 20);
		}
		t[n].flags = 0;
		flat(&t[n], col, z);
		n++;
	}
	return n;
}

static u32 efb0[SW_EFB_PIX * 2], efb1[SW_EFB_PIX * 2];

//efb lines r0 .. r1 (color + z) : one value w/ some noise , or noise (3 images made once , a random xor on top) ;
//a scene only touches the lines of its scissor / copy rect , the rest stays as it was in both runs
static u32 efb_img[3][SW_EFB_PIX * 2];
static void efb_rand(u32 r0, u32 r1)
{
	static bool made;
	if (!made)
	{
		static const u8 noise[] = { 0, 1, 50 };
		for (u32 k = 0; k < 3; k++)
		{
			u32 c = rnd() & 0xFFFFFF, z = rnd() & 0xFFFFFF;
			for (u32 i = 0; i < SW_EFB_PIX; i++)
			{
				efb_img[k][i] = rb(noise[k]) ? rnd() & 0xFFFFFF : c;
				efb_img[k][SW_EFB_PIX + i] = rb(noise[k]) ? rnd() & 0xFFFFFF : z;
			}
		}
		made = true;
	}
	const u32* m = efb_img[rn(3)];
	u32 xc = rnd() & 0xFFFFFF, xz = rnd() & 0xFFFFFF;
	for (u32 i = r0 * SW_EFB_W; i < (r1 + 1) * SW_EFB_W; i++)
	{
		sw_efb[i] = m[i] ^ xc;
		SW_EFB_Z[i] = m[SW_EFB_PIX + i] ^ xz;
	}
}

//efb lines r0 .. r1 , src -> dst (efb layout)
static void efb_cp(u32* dst, const u32* src, u32 r0, u32 r1)
{
	u32 o = r0 * SW_EFB_W, n = (r1 - r0 + 1) * SW_EFB_W * 4;
	memcpy(dst + o, src + o, n);
	memcpy(dst + SW_EFB_PIX + o, src + SW_EFB_PIX + o, n);
}

//the words of lines r0 .. r1 that differ between efb0 and efb1
static u32 efb_diff(u32 r0, u32 r1)
{
	u32 n = 0;
	for (u32 i = r0 * SW_EFB_W; i < (r1 + 1) * SW_EFB_W; i++)
		n += (efb0[i] != efb1[i]) + (efb0[SW_EFB_PIX + i] != efb1[SW_EFB_PIX + i]);
	return n;
}

static u32 lclamp(s32 y)
{
	return y < 0 ? 0 : y > SW_EFB_H - 1 ? SW_EFB_H - 1
	                                    : (u32)y;
}

static void t_draw()
{
	static gx_tri t[16];
	u32 bad = 0, scenes = 400;
	for (u32 s = 0; s < scenes; s++)
	{
		state();
		state_case(s % 8 < 2 ? s % 8 + 1 : 0);
		u32 n = prims(t);
		u32 nd = 1 + rn(2);
		u32 r0 = ey0, r1 = ey1;
		efb_rand(r0, r1);
		efb_cp(efb0, sw_efb, r0, r1);
		//both from the same ring
		u8 ring[SW_RING_BYTES];
		sw_copy_ring(ring, 0);
		for (u32 m = 0; m < 2; m++)
		{
			sw_copy_ring(0, ring);
			efb_cp(sw_efb, efb0, r0, r1);
			sw_generic = m == 1;
			for (u32 d = 0; d < nd; d++)
				gx_be_sw.draw(&S, t, n);
			if (!m)
				efb_cp(efb1, sw_efb, r0, r1);
		}
		//efb1 : fast , sw_efb : generic
		efb_cp(efb0, sw_efb, r0, r1);
		u32 d = efb_diff(r0, r1);
		if (d)
		{
			if (bad < 5)
				printf("FAIL gx_swfast draw scene %u : %u efb words differ (genmode %06x pe %06x zmode %06x blend %06x ztex %06x)\n", s, d, S.bp[BP_GENMODE], S.bp[BP_PE_CTRL], S.bp[BP_ZMODE], S.bp[BP_BLEND], S.bp[BP_ZTEX1]);
			bad++;
		}
	}
	sw_generic = false;
	CHECK_EQ(bad, 0);
}

//coverage : many small / sliver / thin flat prims (the span bounds , full and partial tiles) , ras color out , no z
static void t_cover()
{
	static gx_tri t[256];
	u32 bad = 0, scenes = 40;
	for (u32 s = 0; s < scenes; s++)
	{
		memset(&S, 0, sizeof(S));
		bp(BP_GENMODE, 1 << 4);
		bp(BP_SCISSOR_TL, 342 | 342 << 12);
		bp(BP_SCISSOR_BR, (342 + 527) | (342 + 639) << 12);
		bp(BP_SCISSOR_OFS, 171 | 171 << 10);
		bp(BP_BLEND, rb(50) ? 0x18 : BLEND_ADD);
		bp(BP_FIELD_MASK, rb(70) ? 3 : 1 + rn(2));
		bp(BP_TEV_ORDER, 0);
		bp(BP_TEV_COLOR, 15 | 15 << 4 | 15 << 8 | 10 << 12 | 1 << 19);//rasc
		bp(BP_TEV_ALPHA, 7 << 4 | 7 << 7 | 7 << 10 | 5 << 13 | 1 << 19);//rasa
		bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
		wx0 = (s32)rn(500);
		wy0 = (s32)rn(400);
		u32 n = 0;
		for (; n < 256; n++)
		{
			f64 cx = rf((f32)wx0, (f32)wx0 + 128), cy = rf((f32)wy0, (f32)wy0 + 128), r = rb(60) ? rf(0.5f, 6) : rf(6, 24);
			u32 kind = rn(3);
			for (u32 k = 0; k < 3; k++)
			{
				f64 dx = rf((f32)-r, (f32)r), dy = rf((f32)-r, (f32)r);
				//sliver (an edge near horizontal) , thin (near vertical)
				if (kind == 1 && k)
					dy = rf(-1, 1);
				if (kind == 2 && k)
					dx = rf(-1, 1);
				t[n].v[k] = V(cx + dx, cy + dy);
			}
			t[n].flags = 0;
			flat(&t[n], true, true);
			for (u32 j = 0; j < 4; j++)
				t[n].v[0].clr[0][j] = t[n].v[1].clr[0][j] = t[n].v[2].clr[0][j] = (f32)(1 + rn(4));
		}
		u32 r0 = lclamp(wy0 - 70), r1 = lclamp(wy0 + 200);
		efb_rand(r0, r1);
		efb_cp(efb0, sw_efb, r0, r1);
		//both from the same ring
		u8 ring[SW_RING_BYTES];
		sw_copy_ring(ring, 0);
		for (u32 m = 0; m < 2; m++)
		{
			sw_copy_ring(0, ring);
			efb_cp(sw_efb, efb0, r0, r1);
			sw_generic = m == 1;
			gx_be_sw.draw(&S, t, n);
			if (!m)
				efb_cp(efb1, sw_efb, r0, r1);
		}
		efb_cp(efb0, sw_efb, r0, r1);
		u32 d = efb_diff(r0, r1);
		if (d)
		{
			if (bad < 5)
				printf("FAIL gx_swfast cover scene %u : %u efb words differ\n", s, d);
			bad++;
		}
	}
	sw_generic = false;
	CHECK_EQ(bad, 0);
}

static u8 out0[DST_MAX], out1[DST_MAX];

static void t_copy()
{
	u32 bad = 0, copies = 400;
	for (u32 s = 0; s < copies; s++)
	{
		memset(&S, 0, sizeof(S));
		bp(BP_PE_CTRL, rn(4));
		bp(BP_BLEND, rnd() & 0x18);
		bp(BP_ZMODE, rnd() & 0x10);
		u32 w = rb(5) ? 1 + rn(640) : 1 + rn(100), h = rb(5) ? 1 + rn(528) : 1 + rn(100);
		u32 x = rb(20) ? rn(1024 - w + 1) : rn(640 - (w < 640 ? w : 640) + 1);
		u32 y = rb(20) ? rn(1024 - h + 1) : rn(528 - (h < 528 ? h : 528) + 1);
		bp(BP_COPY_SRC, x | y << 10);
		bp(BP_COPY_SIZE, (w - 1) | (h - 1) << 10);
		bp(BP_COPY_DST, DST >> 5);
		if (rb(40))
		{
			bp(BP_COPY_FILTER0, 21 << 12 | 22 << 18);
			bp(BP_COPY_FILTER1, 21);
		}
		else if (rb(30))
		{
			//this line's weights 64 , the others' 0 or not
			bp(BP_COPY_FILTER0, (rb(50) ? 0 : rnd() & 0xFFF) | 20 << 12 | 22 << 18);
			bp(BP_COPY_FILTER1, 22 | (rb(50) ? 0 : rnd() & 0xFFF) << 6);
		}
		else
		{
			bp(BP_COPY_FILTER0, rnd() & 0xFFFFFF);
			bp(BP_COPY_FILTER1, rnd() & 0x3FFFF);
		}
		bp(BP_CLEAR_AR, rnd() & 0xFFFF);
		bp(BP_CLEAR_GB, rnd() & 0xFFFF);
		bp(BP_CLEAR_Z, rnd() & 0xFFFFFF);
		u32 ctrl = (rnd() & 3) | rn(4) << 7 | (rb(30) ? 1 << 11 : 0);
		u32 lines, stride;
		if (rb(40))
		{
			ctrl |= 1 << 14 | (rb(30) ? rn(4) : 0) << 12;
			u32 sc = 256;
			if (rb(50))
			{
				ctrl |= 1 << 10;
				sc = rb(10) ? 0 : 0x40 + rn(0x1C0);
				bp(BP_COPY_YSCALE, sc);
				sc = sc ? sc : 256;
			}
			stride = (((w + 1) & ~1u) * 2 + 31) & ~31u;
			lines = (h - 1) * 256 / sc + 1;
		}
		else
		{
			u32 tf = rn(16);
			ctrl |= (tf & 7) << 4 | (tf >> 3) << 3 | (rb(50) ? 1 << 9 : 0) | (rb(30) ? 1 << 15 : 0) | (rb(30) ? 1 << 16 : 0);
			u32 ow = ctrl & 1 << 9 ? (w + 1) >> 1 : w, oh = ctrl & 1 << 9 ? (h + 1) >> 1 : h;
			stride = ((ow + 3) / 4) * 64;
			lines = (oh + 3) / 4;
		}
		bp(BP_COPY_STRIDE, stride >> 5);
		bp(BP_COPY, ctrl);
		u32 sz = lines * stride;
		if (sz > DST_MAX)
			continue;
		//the lines read (the filter's above / below) , cleared ; rgb565_z16 : all of them (gx_efb.h)
		u32 r0 = lclamp((s32)y - 1), r1 = lclamp((s32)(y + h));
		if (S.bp[BP_PE_CTRL] == SW_PF_RGB565)
			r0 = 0, r1 = SW_EFB_H - 1;
		efb_rand(r0, r1);
		efb_cp(efb0, sw_efb, r0, r1);
		//both from the same ring
		u8 ring[SW_RING_BYTES];
		sw_copy_ring(ring, 0);
		for (u32 m = 0; m < 2; m++)
		{
			sw_copy_ring(0, ring);
			efb_cp(sw_efb, efb0, r0, r1);
			g_fill(DST, 0xEE, sz);
			sw_generic = m == 1;
			gx_be_sw.op(&S, BP_COPY);
			g_copy_out(m ? out1 : out0, DST, sz);
			if (!m)
				efb_cp(efb1, sw_efb, r0, r1);
		}
		sw_generic = false;
		efb_cp(efb0, sw_efb, r0, r1);
		if (memcmp(out0, out1, sz) || efb_diff(r0, r1))
		{
			if (bad < 5)
				printf("FAIL gx_swfast copy %u : ctrl %06x src %u,%u %ux%u pe %u filter %06x %06x\n", s, ctrl, x, y, w, h, S.bp[BP_PE_CTRL], S.bp[BP_COPY_FILTER0], S.bp[BP_COPY_FILTER1]);
			bad++;
		}
	}
	CHECK_EQ(bad, 0);
}

//deferred tile parallel rasterization (sw_par.cpp) against the serial path : scenes of 1-4 draws (each its own
//random state and prims , a sync , a texture invalidate or new texels w/o one after some) from the same efb ,
//texels and an empty texture cache (the first draws miss it : the covered / early z / skipped miss paths) , drawn
//serially then on 4 threads , sometimes w/ tiny batches (draws over several batches , starts at syncs) , the
//whole efb must match . texels changed w/o an invalidate show what the cache holds (stale or not) : the queue must
//leave it as the serial path does
//triangles in a pixel's top left corner : a bbox , no pixel center (a draw that doesn't reach the tev)
static u32 dots(gx_tri* t)
{
	u32 n = 1 + rn(4);
	for (u32 i = 0; i < n; i++)
	{
		f64 x = (f64)wx0 + rn((u32)(wx1 - wx0 + 1)), y = (f64)wy0 + rn((u32)(wy1 - wy0 + 1));
		t[i].v[0] = V(x + 0.125, y + 0.125);
		t[i].v[1] = V(x + 0.4375, y + 0.125);
		t[i].v[2] = V(x + 0.125, y + 0.4375);
		t[i].flags = 0;
		flat(&t[i], true, true);
	}
	return n;
}

static void t_par()
{
	static gx_tri t[4][16];
	static gx_snap ss[4];
	static u8 tx[5][0x300];
	u32 nt[4], op[4];
	u32 bad = 0, scenes = 1000;
	for (u32 s = 0; s < scenes; s++)
	{
		u32 nd = 1 + rn(4);
		//z 0 and some draws w/ early z less : covered , no quad reaches the tev
		bool z0 = rb(20);
		//fixed : a draw w/ map 0 (constant shading , early z) that reaches the tev or not (z always / less than 0) ,
		//new texels w/o an invalidate , the same draw w/o z : old texels iff the first one decoded them
		u32 fx = s % 16 == 15 ? 1 + rn(2) : 0;
		if (fx)
		{
			nd = 2;
			z0 = true;
		}
		for (u32 d = 0; d < nd; d++)
		{
			//the state of the draw before (the same seq : its copy holds , but for a texture drop between)
			if (d && rb(25))
				S = ss[d - 1];
			else
			{
				state();
				state_case(s % 8 < 2 ? s % 8 + 1 : 0);
				if (z0 && rb(50))
				{
					bp(BP_PE_CTRL, (S.bp[BP_PE_CTRL] & 7) | 1 << 6);
					bp(BP_ZMODE, 1 | 1 << 1 | (rb(50) ? 16 : 0));
				}
			}
			nt[d] = rb(15) ? dots(t[d]) : prims(t[d]);
			ss[d] = S;
			op[d] = rb(40) ? rn(8) : 0;
		}
		if (fx)
		{
			S = ss[0];
			state_case(2);
			bp(BP_ZMODE, 1 | (fx == 1 ? 7 : 1) << 1);
			ss[0] = S;
			bp(BP_ZMODE, 0);
			ss[1] = S;
			nt[1] = nt[0] = prims(t[0]);
			memcpy(t[1], t[0], sizeof(t[0]));
			op[0] = 4;
			op[1] = 0;
		}
		for (u32 k = 0; k < 5; k++)
			for (u32 i = 0; i < 0x300; i++)
				tx[k][i] = (u8)rnd();
		bool tiny = rb(30);
		sw_par_limits(tiny ? 1 + rn(4) : 0, tiny ? 1 + rn(2) : 0);
		efb_rand(0, SW_EFB_H - 1);
		if (z0)
			memset(SW_EFB_Z, 0, SW_EFB_PIX * 4);
		memcpy(efb0, sw_efb, sizeof(efb0));
		for (u32 m = 0; m < 2; m++)
		{
			memcpy(sw_efb, efb0, sizeof(efb0));
			sw_par = m == 1;
			for (u32 i = 0; i < 0x300; i++)
				g_w8(TEX + i, tx[0][i]);
			gx_be_sw.op(&ss[0], BP_TEX_INVAL);
			for (u32 d = 0; d < nd; d++)
			{
				gx_be_sw.draw(&ss[d], t[d], nt[d]);
				//new texels , an invalidate , a sync
				if (op[d] & 4)
					for (u32 i = 0; i < 0x300; i++)
						g_w8(TEX + i, tx[1 + d][i]);
				if (op[d] & 2)
					gx_be_sw.op(&ss[d], BP_TEX_INVAL);
				if (op[d] & 1)
					gx_be_sw.sync();
			}
			sw_wait();
			if (!m)
				memcpy(efb1, sw_efb, sizeof(efb1));
		}
		u32 d = 0;
		for (u32 i = 0; i < SW_EFB_PIX * 2; i++)
			d += efb1[i] != sw_efb[i];
		if (d)
		{
			if (bad < 5)
				printf("FAIL gx_swfast par scene %u : %u efb words differ (%u draws)\n", s, d, nd);
			bad++;
		}
	}
	sw_par = false;
	sw_par_limits(0, 0);
	CHECK_EQ(bad, 0);
}

//what the fast paths / the queue leave in the texture cache : a skipped sample (tex_touch) , the constant shading
//memo's touch passes , the queue's resolve / touch / private + commit must change the cache as the reference does ,
//shown by texels changed w/o an invalidate after the scene : one probe band per map (texc / texa over the map)
//samples it , stale or new texels . scenes : random states w/ 8 maps (flat 1x1 w/ mip bits , small , bad format ,
//or 3 big i4 maps after a fill near the budget : the scene's decodes drop the cache) , texels changed between
//draws ; fixed : one flat draw w/ 3 unused big maps whose first tev pass drops the cache at the 3rd (2 passes)
#define BIG 0x00800000//3 big i4 maps (1024x1024 , the first 4 kb set) , the fill's key after them
#define TEXSZ 0x800

static void map_raw(u32 n, u32 m0, u32 m1, u32 fmt, u32 w, u32 h, u32 pa)
{
	bp(BP_TX(BP_TX_MODE0, n), m0);
	bp(BP_TX(BP_TX_MODE1, n), m1);
	bp(BP_TX(BP_TX_IMAGE0, n), (w - 1) | (h - 1) << 10 | fmt << 20);
	bp(BP_TX(BP_TX_IMAGE1, n), 0);
	bp(BP_TX(BP_TX_IMAGE2, n), 0);
	bp(BP_TX(BP_TX_IMAGE3, n), pa >> 5);
}

static void maps8(bool big)
{
	map_raw(0, rnd() & 0x1FFFFF, rnd() & 0xFFFF, TF_RGBA8, 1, 1, TEX);
	map_raw(1, rnd() & 0x1FFFFF, rnd() & 0xFFFF, TF_RGBA8, 4, 4, TEX + 0x100);
	map_raw(2, rnd() & 0x1FFFFF, rnd() & 0xFFFF, TF_I8, 1, 1, TEX + 0x200);
	map_raw(3, rnd() & 0x1FFFFF, rnd() & 0xFFFF, 7, 1, 1, TEX);
	//1x1 , trilinear , a high max lod (one level all the same)
	map_raw(4, (rnd() & 0x1FFE1F) | 6 << 5, 0xFF00, TF_RGB565, 1, 1, TEX + 0x240);
	if (big)
		for (u32 k = 0; k < 3; k++)
			map_raw(5 + k, rnd() & 0x1F, 0, TF_I4, 1024, 1024 - rn(4), BIG + k * 0x80000);
	else
	{
		map_raw(5, rnd() & 0x1FFFFF, rnd() & 0xFFFF, TF_RGB565, 2, 2, TEX + 0x280);
		map_raw(6, rnd() & 0x1FFFFF, rnd() & 0xFFFF, TF_I4, 1, 2, TEX + 0x2C0);
		map_raw(7, (rnd() & 0x1FFE1F) | (1 + rn(7)) << 5, 0xFF00 | rn(256), TF_RGBA8, 8, 8, TEX + 0x400);
	}
	for (u32 i = 0; i < 2; i++)
	{
		u32 o = S.bp[BP_TEV_ORDER + i] & ~(7u | 7u << 12);
		o |= rn(8) | rn(8) << 12;
		if (rb(50))
			o |= 1 << 6 | 1 << 18;
		bp(BP_TEV_ORDER + i, o);
	}
}

static u8 ta[TEXSZ], tb[TEXSZ];
static u8 biga[3][4096], bigb[3][4096];

static void texels_new()
{
	for (u32 i = 0; i < TEXSZ; i++)
	{
		ta[i] = (u8)rnd();
		tb[i] = (u8)rnd();
	}
	for (u32 k = 0; k < 3; k++)
		for (u32 i = 0; i < 4096; i++)
		{
			biga[k][i] = (u8)rnd();
			bigb[k][i] = (u8)~biga[k][i];
		}
}

static void texels(bool b)
{
	g_copy_in(TEX, b ? tb : ta, TEXSZ);
	for (u32 k = 0; k < 3; k++)
		g_copy_in(BIG + k * 0x80000, b ? bigb[k] : biga[k], 4096);
}

//band k (efb lines 32k ..) : map k's texels
static void probe(const gx_snap& base)
{
	static gx_tri t[2];
	for (u32 k = 0; k < 8; k++)
	{
		S = base;
		bp(BP_GENMODE, 1);
		bp(BP_SCISSOR_OFS, 171 | 171 << 10);
		bp(BP_SCISSOR_TL, 342 | 342 << 12);
		bp(BP_SCISSOR_BR, (342 + 527) | (342 + 639) << 12);
		bp(BP_TEV_ORDER, k | 1 << 6);
		bp(BP_TEV_COLOR, 15 | 15 << 4 | 15 << 8 | 8 << 12 | 1 << 19);//texc
		bp(BP_TEV_ALPHA, 7 << 4 | 7 << 7 | 7 << 10 | 4 << 13 | 1 << 19);//texa
		bp(BP_IND_CMD, 0);
		bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
		bp(BP_BLEND, 0x18);
		bp(BP_ZMODE, 0);
		bp(BP_PE_CTRL, 0);
		bp(BP_FIELD_MASK, 3);
		bp(BP_FOG0 + 3, 0);
		bp(BP_ZTEX1, 0);
		bp(BP_TC_SCALE, 63);
		bp(BP_TC_SCALE + 1, 7);
		bp(BP_TEV_KSEL, 0);
		bp(BP_TEV_KSEL + 1, 0);
		f64 y0 = k * 32, y1 = y0 + 32;
		gx_svtx a = V(0, y0), b = V(256, y0), c = V(256, y1), d = V(0, y1);
		static const f32 uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
		gx_svtx* v[4] = { &a, &b, &c, &d };
		for (u32 i = 0; i < 4; i++)
		{
			v[i]->tex[0][0] = uv[i][0];
			v[i]->tex[0][1] = uv[i][1];
			v[i]->tex[0][2] = 1;
		}
		t[0].v[0] = a;
		t[0].v[1] = b;
		t[0].v[2] = c;
		t[1].v[0] = a;
		t[1].v[1] = c;
		t[1].v[2] = d;
		t[0].flags = t[1].flags = 0;
		gx_be_sw.draw(&S, t, 2);
	}
}

//n big decodes no scene uses (the cache near its budget)
static void fill(u32 n)
{
	static gx_snap f;
	memset(&f, 0, sizeof(f));
	tex_ctx* c = tex_create();
	if (!c)
		return;
	for (u32 i = 0; i < n; i++)
	{
		f.bp[BP_TX(BP_TX_IMAGE0, 0)] = 1023 | (1023 - 8 - i) << 10 | TF_I4 << 20;
		f.bp[BP_TX(BP_TX_IMAGE3, 0)] = (BIG + 0x200000) >> 5;
		tex_setup(c, &f);
		s32 st[4][2] = {};
		u8 o[4][4];
		tex_sample(c, 0, st, 15, o);
	}
	tex_destroy(c);
}

static u32 efbs[2][SW_EFB_PIX * 2];

//one run of a scene , mode 0 fast , 1 generic , 2 queue ; the efb after the scene and the probes
static void stale_run(u32 mode, const gx_snap* ss, gx_tri (*t)[16], const u32* nt, const u32* op, u32 nd, u32 nfill, u32* out)
{
	memcpy(sw_efb, efb0, sizeof(efb0));
	sw_generic = mode == 1;
	sw_par = mode == 2;
	texels(false);
	//an empty cache (ram and tmem images : a preload of 0 lines) , the fill then puts it where it needs to be
	static gx_snap e;
	gx_be_sw.op(&e, BP_TEX_INVAL);
	gx_be_sw.op(&e, BP_PRELOAD);
	sw_wait();
	fill(nfill);
	for (u32 d = 0; d < nd; d++)
	{
		gx_be_sw.draw(&ss[d], t[d], nt[d]);
		if (op[d] & 1)
			gx_be_sw.sync();
		if (op[d] & 2)
			texels(true);
	}
	texels(true);
	gx_be_sw.sync();
	probe(ss[0]);
	sw_wait();
	memcpy(out, sw_efb, sizeof(efb0));
}

static u32 stale_cmp(bool par, const gx_snap* ss, gx_tri (*t)[16], const u32* nt, const u32* op, u32 nd, u32 nfill)
{
	stale_run(par ? 0 : 1, ss, t, nt, op, nd, nfill, efbs[0]);
	stale_run(par ? 2 : 0, ss, t, nt, op, nd, nfill, efbs[1]);
	sw_generic = sw_par = false;
	u32 d = 0;
	for (u32 i = 0; i < SW_EFB_PIX * 2; i++)
		d += efbs[0][i] != efbs[1][i];
	return d;
}

//par : the queue against serial fast , else fast against generic
static void t_stale(bool par, bool big, u32 scenes)
{
	static gx_tri t[4][16];
	static gx_snap ss[4];
	u32 nt[4], op[4];
	u32 bad = 0;
	for (u32 s = 0; s < scenes; s++)
	{
		texels_new();
		u32 nd = 1 + rn(3);
		bool z0 = rb(30);
		for (u32 d = 0; d < nd; d++)
		{
			if (d && rb(25))
				S = ss[d - 1];
			else
			{
				state();
				state_case(s % 8 < 2 ? s % 8 + 1 : 0);
				maps8(big);
				if (z0 && rb(50))
				{
					bp(BP_PE_CTRL, (S.bp[BP_PE_CTRL] & 7) | 1 << 6);
					bp(BP_ZMODE, 1 | (rb(50) ? 1 : 7) << 1 | (rb(50) ? 16 : 0));
				}
			}
			nt[d] = rb(25) ? dots(t[d]) : prims(t[d]);
			ss[d] = S;
			op[d] = rn(4);
		}
		efb_rand(0, SW_EFB_H - 1);
		if (z0)
			memset(SW_EFB_Z, 0, SW_EFB_PIX * 4);
		memcpy(efb0, sw_efb, sizeof(efb0));
		u32 d = stale_cmp(par, ss, t, nt, op, nd, big ? 18 + rn(7) : 0);
		if (d)
		{
			if (bad < 5)
				printf("FAIL gx_swfast stale%s%s scene %u : %u efb words differ (%u draws)\n", par ? " par" : "", big ? " big" : "", s, d, nd);
			bad++;
		}
	}
	CHECK_EQ(bad, 0);
}

//stages 0-2 sample the big maps 5 6 7 , no input reads them : kind 0 spans (no z) , 1 constant quads (early z
//always) , 2 late z less , 3 colors vary (quads , not flat) ; s & 4 : one triangle
static void t_stale_fixed(bool par, u32 scenes)
{
	static gx_tri t[4][16];
	static gx_snap ss[4];
	u32 nt[4] = {}, op[4] = {};
	u32 bad = 0;
	for (u32 s = 0; s < scenes; s++)
	{
		texels_new();
		memset(&S, 0, sizeof(S));
		u32 kind = s % 4;
		bp(BP_GENMODE, 1 | 1 << 4 | 2 << 10);
		bp(BP_SCISSOR_OFS, 171 | 171 << 10);
		bp(BP_SCISSOR_TL, 342 | 342 << 12);
		bp(BP_SCISSOR_BR, (342 + 527) | (342 + 639) << 12);
		wx0 = wy0 = 0;
		wx1 = 639;
		wy1 = 527;
		maps8(true);
		bp(BP_TEV_ORDER, (5 | 1 << 6) | (6 | 1 << 6) << 12);
		bp(BP_TEV_ORDER + 1, 7 | 1 << 6);
		for (u32 k = 0; k < 3; k++)
		{
			bp(BP_TEV_COLOR + k * 2, 15 | 15 << 4 | 15 << 8 | 10 << 12 | 1 << 19);//rasc
			bp(BP_TEV_ALPHA + k * 2, 7 << 4 | 7 << 7 | 7 << 10 | 5 << 13 | 1 << 19);//rasa
			bp(BP_IND_CMD + k, 0);
		}
		bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
		bp(BP_BLEND, 0x18);
		bp(BP_FIELD_MASK, 3);
		bp(BP_TC_SCALE, 63);
		bp(BP_TC_SCALE + 1, 7);
		bp(BP_PE_CTRL, kind == 1 ? 1 << 6 : 0);
		static const u32 zm[4] = { 0, 1 | 7 << 1 | 16, 1 | 1 << 1 | 16, 0 };
		bp(BP_ZMODE, zm[kind]);
		nt[0] = prims(t[0]);
		if (s & 4)
			nt[0] = 1;
		for (u32 i = 0; i < nt[0]; i++)
			flat(&t[0][i], kind != 3, true);
		ss[0] = S;
		efb_rand(0, SW_EFB_H - 1);
		memcpy(efb0, sw_efb, sizeof(efb0));
		u32 d = stale_cmp(par, ss, t, nt, op, 1, 23);
		if (d)
		{
			if (bad < 5)
				printf("FAIL gx_swfast stale fixed%s scene %u kind %u : %u efb words differ\n", par ? " par" : "", s, kind, d);
			bad++;
		}
	}
	CHECK_EQ(bad, 0);
}

//a test sampler (sw_trace's , the fpga model's) sees every quad on this thread : the queue draws serially
static __thread bool on_main;
static u32 off_main;
static void smp_main(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	if (!on_main)
		__atomic_fetch_add(&off_main, 1, __ATOMIC_RELAXED);
	tex_sample(t, map, st, mask, out);
}

static void t_sampler()
{
	static gx_tri t[16];
	on_main = true;
	u32 bad = 0;
	for (u32 s = 0; s < 16; s++)
	{
		state();
		state_case(2);
		//early z less : a miss goes to the queue alone (sw_par.cpp miss) w/o the sampler check
		bp(BP_PE_CTRL, (S.bp[BP_PE_CTRL] & 7) | 1 << 6);
		bp(BP_ZMODE, 1 | 1 << 1 | 16);
		u32 n = prims(t);
		efb_rand(0, SW_EFB_H - 1);
		memcpy(efb0, sw_efb, sizeof(efb0));
		for (u32 m = 0; m < 2; m++)
		{
			memcpy(sw_efb, efb0, sizeof(efb0));
			sw_par = m == 1;
			gx_be_sw.op(&S, BP_TEX_INVAL);
			tev_set_sampler(sw_tev, smp_main);
			gx_be_sw.draw(&S, t, n);
			sw_wait();
			tev_set_sampler(sw_tev, 0);
			memcpy(efbs[m], sw_efb, sizeof(efb0));
		}
		sw_par = false;
		u32 d = 0;
		for (u32 i = 0; i < SW_EFB_PIX * 2; i++)
			d += efbs[0][i] != efbs[1][i];
		bad += d != 0;
	}
	if (off_main)
		printf("FAIL gx_swfast sampler : %u samples off this thread\n", off_main);
	CHECK_EQ(off_main, 0);
	CHECK_EQ(bad, 0);
}

//the images the cache drops while draws are queued (tex_hold) : a draw re-decoding a big map after every
//invalidate (no copy , no wait) keeps them w/in the budget , and a sync w/ nothing queued frees them
static void t_grave()
{
	static gx_tri t[2];
	memset(&S, 0, sizeof(S));
	bp(BP_GENMODE, 1 | 1 << 4);
	bp(BP_SCISSOR_OFS, 171 | 171 << 10);
	bp(BP_SCISSOR_TL, 342 | 342 << 12);
	bp(BP_SCISSOR_BR, (342 + 527) | (342 + 639) << 12);
	map_raw(0, 0, 0, TF_I4, 1024, 1024, BIG);
	bp(BP_TEV_ORDER, 0 | 1 << 6);
	bp(BP_TEV_COLOR, 15 | 15 << 4 | 15 << 8 | 8 << 12 | 1 << 19);//texc
	bp(BP_TEV_ALPHA, 7 << 4 | 7 << 7 | 7 << 10 | 5 << 13 | 1 << 19);//rasa
	bp(BP_ALPHA_TEST, 7 << 16 | 7 << 19);
	bp(BP_BLEND, 0x18);
	bp(BP_FIELD_MASK, 3);
	wx0 = wy0 = 0;
	wx1 = 639;
	wy1 = 527;
	sw_par = true;
	gx_be_sw.op(&S, BP_TEX_INVAL);
	sw_wait();
	//a small triangle (covered , no z : the miss is touched and queued)
	t[0].v[0] = V(10, 10);
	t[0].v[1] = V(30, 10);
	t[0].v[2] = V(10, 30);
	t[0].flags = 0;
	u32 most = 0;
	for (u32 i = 0; i < 40; i++)
	{
		gx_be_sw.draw(&S, t, 1);
		gx_be_sw.op(&S, BP_TEX_INVAL);
		gx_be_sw.sync();
		if (tex_held() > most)
			most = tex_held();
	}
	if (most > TEX_BUDGET + TEX_COST_MAX)
		printf("FAIL gx_swfast grave : %u bytes held\n", most);
	CHECK(most && most <= TEX_BUDGET + TEX_COST_MAX);
	sw_wait();
	CHECK_EQ(tex_held(), 0);
	//the whole efb (a batch starts at the sync) , then an invalidate : the syncs after it free the image
	t[0].v[0] = V(-1, -1);
	t[0].v[1] = V(2000, -1);
	t[0].v[2] = V(-1, 2000);
	gx_be_sw.draw(&S, t, 1);
	gx_be_sw.sync();
	gx_be_sw.op(&S, BP_TEX_INVAL);
	CHECK(tex_held() != 0);
	for (u32 i = 0; i < 100000000 && tex_held(); i++)
		gx_be_sw.sync();
	CHECK_EQ(tex_held(), 0);
	sw_wait();
	sw_par = false;
}

static int gx_swfast_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_swfast : sw backend not active , skipped\n");
		return 0;
	}
	sw_shade_hook = 0;
	//texels : 1x1 rgba8 (a r , g b) , 4x4 rgba8 , 1x1 i8
	for (u32 i = 0; i < 0x300; i++)
		g_w8(TEX + i, (u8)rnd());
	t_draw();
	t_cover();
	t_copy();
	t_stale(false, false, 100);
	t_stale(false, true, 6);
	t_stale_fixed(false, 16);
	if (!sw_par_init(4))
	{
		printf("FAIL gx_swfast par : no threads\n");
		fails++;
	}
	else
	{
		t_par();
		t_stale(true, false, 100);
		t_stale(true, true, 6);
		t_stale_fixed(true, 16);
		t_sampler();
		t_grave();
		sw_par = true;
		sw_par_term();
	}
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gx_swfast, gx_swfast_tests);
