//gx webgpu tev module (wgsl/tev.wgsl) vs the sw golden model (tev/tev.cpp) , NGC_GX_WEBGPU builds w/ an
//adapter , skipped otherwise :
//  probes : random tev states (every bp word the tev reads random : stages , ind stages , matrices incl
//    dynamic , ind cmds , orders , color/alpha envs incl compares , konst , swaps , regs , alpha test , z
//    texture) on random quads (colors , z , texcoords up to the saturation limits) , textures from a fake
//    sampler both sides share (a hash of map + coordinates) , tev_probe vs tev_shade : colors , z , mask
//  efb : random tev states w/o textures through both whole backends (z texture , alpha test , ras swaps ,
//    bump ras of a 0 texel) , then the whole efb must match
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/tev/tev.h"
#include "platform/plat.h"
#ifdef NGC_GX_WEBGPU
#include "gc/gx/webgpu/wg.h"
#endif

#ifdef NGC_GX_WEBGPU
static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

static u32 rs;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}

//the fake sampler , tev.wgsl's tev_fake_px
static u32 salt;
static void fake(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	(void)t;
	//all 4 coordinates count , as w/ a lod
	u32 q = salt;
	for (u32 p = 0; p < 4; p++)
		q = q * 33 + (u32)st[p][0] * 5 + (u32)st[p][1];
	for (u32 p = 0; p < 4; p++)
	{
		//as tex_sample : the mask's pixels only
		if (!(mask >> p & 1))
			continue;
		u32 h = ((u32)st[p][0] * 0x9E3779B1u) ^ ((u32)st[p][1] * 0x85EBCA77u) ^ ((map + 1) * 0xC2B2AE3Du) ^ q;
		h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
		h = (h ^ (h >> 12)) * 0x297A2D39u;
		h ^= h >> 15;
		u32 v = h & 0x10000 ? h & 0xC0C0C0C0u : h;
		for (u32 c = 0; c < 4; c++)
			out[p][c] = (u8)(v >> (c * 8));
	}
}

//a random tev state , tex : textures allowed (else no tex stages , no ind stages)
static void rstate(gx_snap* s, bool tex)
{
	memset(s, 0, sizeof(*s));
	u32* bp = s->bp;
	u32 nind = tex ? (rnd() % 8 == 0 ? 5 + rnd() % 3 : rnd() % 5) : 0;
	u32 ns = rnd() & 1 ? rnd() % 4 : rnd() % 16;
	bp[BP_GENMODE] = (rnd() & 0x3FF) | ns << 10 | nind << 16;
	for (u32 i = 0; i < 9; i++)
		bp[BP_IND_MTX + i] = rnd() & 0xFFFFFF;
	//small exponents keep the offsets in range more often
	if (rnd() & 1)
		for (u32 i = 0; i < 9; i++)
			bp[BP_IND_MTX + i] = (bp[BP_IND_MTX + i] & 0x3FFFFF) | (i % 3 == 2 ? 1 : rnd() % 4) << 22;
	for (u32 i = 0; i < 16; i++)
	{
		bp[BP_IND_CMD + i] = rnd() & 3 ? rnd() & 0x1FFFFF : 0;
		bp[BP_TEV_COLOR + i * 2] = rnd() & 0xFFFFFF;
		bp[BP_TEV_ALPHA + i * 2] = rnd() & 0xFFFFFF;
	}
	for (u32 i = 0; i < 8; i++)
	{
		bp[BP_TEV_ORDER + i] = rnd() & 0xFFFFFF;
		if (!tex)
			bp[BP_TEV_ORDER + i] &= ~(1u << 6 | 1u << 18);
		bp[BP_TEV_KSEL + i] = rnd() & 0xFFFFFF;
		s->tevreg[0][i] = rnd() & 0xFFFFFF;
		s->tevreg[1][i] = rnd() & 0xFFFFFF;
		//small regs : more in range lerps / compares
		if (rnd() & 1)
			s->tevreg[0][i] &= 0x0FF0FF;
	}
	bp[BP_IND_SCALE0] = rnd() & 0xFFFF;
	bp[BP_IND_SCALE1] = rnd() & 0xFFFF;
	bp[BP_IND_REF] = rnd() & 0xFFFFFF;
	bp[BP_ALPHA_TEST] = rnd() & 0xFFFFFF;
	bp[BP_ZTEX0] = rnd() & 0xFFFFFF;
	bp[BP_ZTEX1] = rnd() & 15;
	s->seq = rnd();
}

static s32 rtc()
{
	switch (rnd() % 4)
	{
	case 0:
		return (s32)(rnd() % 4096) - 2048;
	case 1:
		return (s32)(rnd() % (1 << 20)) - (1 << 19);
	case 2:
		return (s32)(rnd() % (1 << 25)) - (1 << 24);
	default:
		return rnd() & 1 ? (1 << 24) - 1 - (s32)(rnd() % 4) : -(1 << 24) + (s32)(rnd() % 4);
	}
}

#define NQ 1024
#define NS 64
#define QW 108

static void t_probe()
{
	WGPUComputePipeline pp = wg_pipeline("tev_probe");
	CHECK(pp != 0);
	if (!pp)
		return;
	gx_snap* sn = (gx_snap*)malloc(NS * sizeof(gx_snap));
	u32* slots = (u32*)malloc(NS * WG_ST_WORDS * 4);
	u32* in = (u32*)malloc(NQ * QW * 4);
	u32* out = (u32*)malloc(NQ * 64);
	gx_quad* qs = (gx_quad*)malloc(NQ * sizeof(gx_quad));
	tev_ctx* t = tev_create();
	tev_set_sampler(t, fake);
	u32 bad = 0, nmask = 0, nztex = 0;
	for (u32 round = 0; round < 128; round++)
	{
		memset(slots, 0, NS * WG_ST_WORDS * 4);
		for (u32 s = 0; s < NS; s++)
		{
			rstate(&sn[s], true);
			u32* w = slots + s * WG_ST_WORDS;
			memcpy(w + WG_SW_BP, sn[s].bp, sizeof(sn[s].bp));
			memcpy(w + WG_SW_TEVREG, sn[s].tevreg, sizeof(sn[s].tevreg));
			w[WG_SW_SEQ] = sn[s].seq;
			wg_tev_state(&sn[s], w + WG_SA_TEV);
		}
		for (u32 i = 0; i < NQ; i++)
		{
			gx_quad* q = &qs[i];
			memset(q, 0, sizeof(*q));
			q->mask = 1 + rnd() % 15;
			for (u32 p = 0; p < 4; p++)
			{
				q->z[p] = rnd() & 0xFFFFFF;
				for (u32 c = 0; c < 2; c++)
					for (u32 j = 0; j < 4; j++)
						q->clr[c][p][j] = rnd() & 7 ? (s32)(rnd() & 255) : (s32)(rnd() % 400) - 72;
			}
			for (u32 p = 0; p < 6; p++)
				q->zf[p] = rnd() & 0xFFFFFF;
			//texcoords : per coord a base , pixels near it (lod like quads) or random
			for (u32 c = 0; c < 8; c++)
			{
				s32 b0 = rtc(), b1 = rtc();
				bool near = (rnd() & 3) != 0;
				for (u32 p = 0; p < 4; p++)
				{
					q->tc[c][p][0] = near ? b0 + (s32)(rnd() % 256) : rtc();
					q->tc[c][p][1] = near ? b1 + (s32)(rnd() % 256) : rtc();
				}
			}
			u32* w = in + i * QW;
			w[0] = rnd() % NS;
			w[1] = q->mask;
			memcpy(w + 2, q->z, 16);
			memcpy(w + 6, q->clr, 128);
			memcpy(w + 38, q->tc, 256);
			memcpy(w + 102, q->zf, 24);
		}
		salt = rnd() | 1;
		u32 prm[2] = { NQ, salt };
		wg_write(WG_B_ST, 0, slots, NS * WG_ST_WORDS * 4);
		wg_write(WG_B_TILE, WG_TL_IDX * 4, in, NQ * QW * 4);
		wg_run(pp, prm, 2, NQ / 64, 1, 1);
		wg_read(WG_B_OUT, 0, out, NQ * 64);
		u32 last = ~0u;
		for (u32 i = 0; i < NQ; i++)
		{
			u32 s = in[i * QW];
			if (s != last)
			{
				tev_setup(t, &sn[s]);
				last = s;
			}
			gx_quad_out o;
			tev_shade(t, 0, &qs[i], &o);
			u32 want[10];
			for (u32 p = 0; p < 4; p++)
			{
				want[p] = o.c[p][0] | o.c[p][1] << 8 | o.c[p][2] << 16 | (u32)o.c[p][3] << 24;
				want[4 + p] = o.z[p];
			}
			want[8] = o.mask;
			want[9] = o.zf;
			nmask += o.mask != qs[i].mask;
			nztex += (sn[s].bp[BP_ZTEX1] >> 2 & 3) != 0;
			const u32* g = out + i * 16;
			if (memcmp(g, want, sizeof(want)) != 0 && bad++ < 8)
				for (u32 j = 0; j < 10; j++)
					if (g[j] != want[j])
						printf("FAIL tev_probe round %u quad %u (state %u , %u stages , %u ind) word %u : gpu 0x%08X sw 0x%08X\n", round, i,
						       s, ((sn[s].bp[BP_GENMODE] >> 10) & 15) + 1, (sn[s].bp[BP_GENMODE] >> 16) & 7, j, g[j], want[j]);
		}
	}
	CHECK_EQ(bad, 0);
	//the sweep must exercise the alpha test and z texture
	CHECK(nmask > 0);
	CHECK(nztex > 0);
	tev_destroy(t);
	free(sn);
	free(slots);
	free(in);
	free(out);
	free(qs);
}

static void rtri(gx_tri* t)
{
	s32 cx = 400 + (s32)(rnd() % 600), cy = 400 + (s32)(rnd() % 500), r = rnd() & 1 ? 40 : 300;
	for (u32 k = 0; k < 3; k++)
	{
		gx_svtx* v = &t->v[k];
		memset(v, 0, sizeof(*v));
		v->x = (cx + (s32)(rnd() % (u32)(2 * r)) - r) * 12 + (s32)(rnd() % 12);
		v->y = (cy + (s32)(rnd() % (u32)(2 * r)) - r) * 12 + (s32)(rnd() % 12);
		v->z = (f32)(rnd() & 0xFFFFFF);
		v->w = 1.0f;
		for (u32 c = 0; c < 2; c++)
			for (u32 j = 0; j < 4; j++)
				v->clr[c][j] = (f32)(rnd() & 255);
	}
	t->flags = 0;
}

static void t_efb()
{
	u32* wfb = (u32*)malloc(WG_FB_BYTES);
	memset(sw_efb, 0, SW_EFB_PIX * 8);
	gx_be_webgpu.reset();
	sw_shade_hook = 0;
	gx_snap s;
	for (u32 round = 0; round < 32; round++)
	{
		rstate(&s, false);
		s.bp[BP_GENMODE] = (s.bp[BP_GENMODE] & ~0x7Fu) | (rnd() % 3) << 4;
		s.bp[BP_PE_CTRL] = rnd() & 1 ? 0 : 1 << 6;
		s.bp[BP_ZMODE] = (rnd() & 3 ? 1 : 0) | (rnd() % 8) << 1 | 1 << 4;
		s.bp[BP_BLEND] = 8 | 1 << 4;
		s.bp[BP_FIELD_MASK] = 3;
		s.bp[BP_SCISSOR_OFS] = 171 | 171 << 10;
		s.bp[BP_SCISSOR_TL] = 342 | 342 << 12;
		s.bp[BP_SCISSOR_BR] = (342 + 527) | (342 + 639) << 12;
		if (rnd() & 1)
		{
			//fog , its z from the z texture's texels when there is one
			s.bp[BP_FOG0] = (rnd() & 0x7FF) | (125 + rnd() % 5) << 11;
			s.bp[BP_FOG0 + 3] = (rnd() & 0x7FF) | (120 + rnd() % 7) << 11 | 1 << 20 | (1 + rnd() % 7) << 21;
			s.bp[BP_FOG_COLOR] = rnd() & 0xFFFFFF;
		}
		s.seq = round + 1;
		gx_tri t[16];
		u32 n = 1 + rnd() % 16;
		for (u32 i = 0; i < n; i++)
			rtri(&t[i]);
		gx_be_sw.draw(&s, t, n);
		gx_be_webgpu.draw(&s, t, n);
		wg_fb_copy(wfb);
		u32 i = 0;
		while (i < WG_FB_WORDS && wfb[i] == sw_efb[i])
			i++;
		if (i < WG_FB_WORDS)
		{
			u32 p = i % (GX_EFB_W * GX_EFB_H);
			printf("FAIL gx_wgpu_tev efb round %u : %s %u,%u sw 0x%06X webgpu 0x%06X\n", round, i >= GX_EFB_W * GX_EFB_H ? "z" : "color",
			       p % GX_EFB_W, p / GX_EFB_W, sw_efb[i], wfb[i]);
			fails++;
			break;
		}
	}
	free(wfb);
}

static int gx_wgpu_tev_tests()
{
	fails = 0;
	gxt_mode(true);
	if (gx_be != &gx_be_sw)
	{
		printf("gx_wgpu_tev : sw backend not active , skipped\n");
		return 0;
	}
	u64 t0 = plat_time_us();
	if (!gx_be_webgpu.init())
	{
		gx_be_webgpu.term();
		if (!wg_no_adapter)
		{
			printf("gx_wgpu_tev : webgpu init failed\n");
			return 1;
		}
		printf("gx_wgpu_tev : no adapter , skipped\n");
		return 0;
	}
	u64 t1 = plat_time_us();
	rs = 0x7E57AB1Eu;
	t_probe();
	u64 t2 = plat_time_us();
	t_efb();
	printf("gx_wgpu_tev : init %u ms , probes %u ms , efb %u ms\n", (u32)((t1 - t0) / 1000), (u32)((t2 - t1) / 1000),
	       (u32)((plat_time_us() - t2) / 1000));
	CHECK(!gx_be_failed);
	gx_be_webgpu.term();
	gc_reset(0x80003100);
	return fails;
}
#else
static int gx_wgpu_tev_tests()
{
	printf("gx_wgpu_tev : not built (NGC_GX_WEBGPU=OFF) , skipped\n");
	return 0;
}
#endif
UNIT_TEST(gx_wgpu_tev, gx_wgpu_tev_tests);
