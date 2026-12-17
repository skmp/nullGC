//differential fuzz (gx_model --fuzz n) : the model's setup unit and plane evaluation against setup.cpp on random
//triangles (slivers , lines , extreme depths and coordinates) , its texture unit , pe and copy unit against the sw renderer's
//functions (tex_sample , sw_pe_quad , sw_copy) on random state , the parts homebrew programs leave out (every
//texture format , tlut format , wrap / filter / mip mode , level outside ram , blend / subtract / logic , dither ,
//dst alpha , fog , efb formats , every copy format , box filter , gamma , y scale , z source , intensity , clears
//w/ pending tiles) . needs the emulator's guest ram and sw backend (gc_init) for the sw side
#include "mdl.h"
#include "gc/gc.h"
#include "gc/gc_config.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/mem/gmem.h"
#include <math.h>

static u64 rs;

static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 7;
	rs ^= rs << 17;
	return (u32)(rs >> 16);
}

static u32 rn(u32 n)
{
	return n ? rnd() % n : 0;
}

static u32 fails, shown;
static bool fz_verbose;

static void fail(const char* what)
{
	fails++;
	if (shown++ < 20 || fz_verbose)
		printf("gx_model fuzz: %s\n", what);
}

//texture maps : random map state over random ram / tmem bytes
static void fuzz_tex(mdl* m, tex_ctx* tx, u32 iters)
{
	static const u8 fm[] = { 0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 14, 7, 11, 15 };
	u32 rsz = (u32)m->ram.size();
	for (u32 it = 0; it < iters; it++)
	{
		gx_snap st;
		memset(&st, 0, sizeof(st));
		for (u32 n = 0; n < 8; n++)
		{
			u32 fmt = fm[rn(100) < 95 ? rn(11) : 11 + rn(3)];
			u32 w = rn(8) ? 1 + rn(rn(4) ? 64 : 300) : 1 << rn(8), h = rn(8) ? 1 + rn(rn(4) ? 64 : 300) : 1 << rn(8);
			u32 bias = rn(4) ? rn(64) - 32 : rn(256);
			u32 m0 = rn(4) | rn(4) << 2 | rn(2) << 4 | rn(8) << 5 | rn(2) << 8 | (bias & 0xFF) << 9;
			u32 lo = rn(4) ? 0 : rn(160), hi = rn(3) ? rn(176) : 0xFF;
			u32 m1 = lo | hi << 8;
			u32 tm = rn(3) == 0;
			u32 pa = rn(8) ? rn(rsz) & ~31u : rsz - (rn(64) << 5);
			st.bp[BP_TX(BP_TX_MODE0, n)] = m0;
			st.bp[BP_TX(BP_TX_MODE1, n)] = m1;
			st.bp[BP_TX(BP_TX_IMAGE0, n)] = (w - 1) | (h - 1) << 10 | fmt << 20;
			st.bp[BP_TX(BP_TX_IMAGE1, n)] = rn(0x8000) | tm << 21;
			st.bp[BP_TX(BP_TX_IMAGE2, n)] = rn(0x8000);
			st.bp[BP_TX(BP_TX_IMAGE3, n)] = pa >> 5;
			st.bp[BP_TX(BP_TX_TLUT, n)] = rn(0x400) | rn(4) << 10;
		}
		st.seq = it + 1;
		tex_setup(tx, &st);
		mdl_map mp[8];
		for (u32 n = 0; n < 8; n++)
			mdl_tex_setup(&mp[n], &st, n, m);
		for (u32 q = 0; q < 16; q++)
		{
			u32 n = rn(8);
			s32 c[4][2];
			s32 sc = rn(4) ? 1 << rn(12) : rn(1 << 20);
			s32 bs = (s32)rn(1 << 17) - (1 << 16), bt = (s32)rn(1 << 17) - (1 << 16);
			if (!rn(8))
				bs *= 128, bt *= 128;
			for (u32 i = 0; i < 4; i++)
			{
				c[i][0] = bs + (s32)(i & 1) * sc + (s32)rn(1 + sc / 4);
				c[i][1] = bt + (s32)(i >> 1) * sc + (s32)rn(1 + sc / 4);
			}
			u32 mask = 1 + rn(15);
			u8 a[4][4], b[4][4];
			memset(a, 0, sizeof(a));
			memset(b, 0, sizeof(b));
			tex_sample(tx, n, c, mask, a);
			mdl_tex_sample(m, &mp[n], c, mask, b);
			for (u32 i = 0; i < 4; i++)
				if ((mask >> i & 1) && memcmp(a[i], b[i], 4))
				{
					char e[200];
					snprintf(e, sizeof(e), "tex iter %u : map %u fmt %u %ux%u mode0 %06X mode1 %04X tmem %u px %u : sw %u %u %u %u model %u %u %u %u",
					         it, n, mp[n].fmt, mp[n].l[0].w, mp[n].l[0].h, st.bp[BP_TX(BP_TX_MODE0, n)], st.bp[BP_TX(BP_TX_MODE1, n)], mp[n].tmem, i,
					         a[i][0], a[i][1], a[i][2], a[i][3], b[i][0], b[i][1], b[i][2], b[i][3]);
					fail(e);
					break;
				}
		}
	}
}

//setup and planes : a random triangle through mdl_su_prim and gx_prim_setup , then the prim's pixels in a few tiles it
//touches through the walker / attribute unit and gx_px_*
static f32 rf(s32 lo, s32 hi)//2^lo .. 2^hi
{
	return ldexpf(1.0f + (f32)rn(1 << 23) / (1 << 23), lo + (s32)rn((u32)(hi - lo)));
}
static f32 rodd(f32 v)//rarely something that isn't a number a game sends
{
	static const u32 b[] = { 0, 0x80000000, 0x7F800000, 0xFF800000, 0x7FC00000, 1, 0x807FFFFF, 0x7F7FFFFF, 0x00800000 };
	if (!rn(200))
		memcpy(&v, &b[rn(9)], 4);
	return v;
}

static void rtri(gx_tri* t, gx_rs* rs)
{
	memset(rs, 0, sizeof(*rs));
	rs->ofs_x = rn(4) ? 342 : (s32)rn(1024) * 2;
	rs->ofs_y = rn(4) ? 342 : (s32)rn(1024) * 2;
	rs->sc_x1 = GX_EFB_W - 1;
	rs->sc_y1 = GX_EFB_H - 1;
	if (!rn(3))
	{
		rs->sc_x0 = (s32)rn(GX_EFB_W);
		rs->sc_y0 = (s32)rn(GX_EFB_H);
		rs->sc_x1 = rs->sc_x0 + (s32)rn((u32)(GX_EFB_W - rs->sc_x0));
		rs->sc_y1 = rs->sc_y0 + (s32)rn((u32)(GX_EFB_H - rs->sc_y0));
	}
	rs->ntex = rn(4) ? rn(3) : rn(9);
	rs->ncol = rn(3);
	for (u32 i = 0; i < 16; i++)
		rs->tcs[i >> 1][i & 1] = rn(3) ? 1u << rn(11) : 1 + rn(rn(8) ? 1024 : 65536);
	//position : a size from under a pixel to the whole 14 bit space , sometimes a sliver
	u32 sz = 8u << rn(12), sliver = rn(4) == 0;
	s32 bx = (rs->ofs_x + (s32)rn(GX_EFB_W)) * GX_SU_ONE, by = (rs->ofs_y + (s32)rn(GX_EFB_H)) * GX_SU_ONE;
	s32 dx = (s32)rn(sz) - (s32)(sz / 2), dy = (s32)rn(sz) - (s32)(sz / 2);
	bool same = rn(2), qone = rn(4) != 0, qsame = rn(2);
	s32 te = (s32)rn(24) - 14, we = (s32)rn(40) - 20, wr = 1 + (s32)rn(rn(4) ? 4 : 24);
	f32 w = rf(we, we + wr), q = rf(-4, 4);
	for (u32 k = 0; k < 3; k++)
	{
		gx_svtx* v = &t->v[k];
		v->x = bx + (sliver ? dx * (s32)k + (s32)rn(5) - 2 : (s32)rn(sz) - (s32)(sz / 2));
		v->y = by + (sliver ? dy * (s32)k + (s32)rn(5) - 2 : (s32)rn(sz) - (s32)(sz / 2));
		//the xf's clamp , corners of widened lines up to 255 outside
		v->x = mdl_clampi(v->x, -255, GX_SU_MAX + 255);
		v->y = mdl_clampi(v->y, -255, GX_SU_MAX + 255);
		v->z = rodd(rn(8) ? (f32)rn(1 << 24) : (f32)(rn(2) * 0xFFFFFF));
		v->w = rodd(same ? w : rf(we, we + wr));
		for (u32 i = 0; i < 8; i++)
			v->clr[i >> 2][i & 3] = rodd(rn(8) ? (f32)rn(65536) / 256 : (f32)rn(2) * 255);
		for (u32 i = 0; i < 8; i++)
		{
			for (u32 j = 0; j < 2; j++)
			{
				f32 s = rn(8) ? rf(te - 4, te) : (f32)((s32)rn(9) - 4);
				v->tex[i][j] = rodd(rn(2) ? s : -s);
			}
			v->tex[i][2] = rodd(qone ? 1.0f : qsame ? q
			                                        : (rn(8) ? 1.0f : -1.0f) * rf(-4, 4));
		}
	}
}

static u32 su_px, su_tri;
static void fuzz_su(u32 iters)
{
	for (u32 q = 1 << 20; q < 1 << 21; q++)
		if (mdl_rcp21(q) != ((u64)1 << 41) / q)
		{
			fail("rcp21 : not floor(2^41 / q)");
			break;
		}
	for (u32 it = 0; it < iters; it++)
	{
		gx_tri t;
		gx_rs rs;
		rtri(&t, &rs);
		gx_prim p, o;
		char e[200];
		memset(&p, 0, sizeof(p));
		bool ok = gx_prim_setup(&rs, &t, &p);
		if (mdl_su_prim(&rs, &t, &o) != ok)
			fail("setup : one drops the triangle");
		if (!ok)
			continue;
		su_tri++;
		//the z plane : the unit keeps 48 bits
		gx_prim z = p;
		u32* zw = z.z.k;
		for (u32 i = 1; i < 6; i += 2)
			zw[i] = (u32)(s32)(s16)zw[i];
		if (memcmp(&z, &o, sizeof(z)))
		{
			u32 i = 0;
			while (((u32*)&z)[i] == ((u32*)&o)[i])
				i++;
			snprintf(e, sizeof(e), "setup iter %u : word %u : setup.cpp %08X unit %08X", it, i, ((u32*)&z)[i], ((u32*)&o)[i]);
			fail(e);
		}
		for (u32 n = 0; n < 3; n++)
		{
			s32 X0 = (p.x0 + (s32)rn((u32)(p.x1 - p.x0 + 1))) & ~31, Y0 = (p.y0 + (s32)rn((u32)(p.y1 - p.y0 + 1))) & ~31;
			s32 y0 = p.y0 > Y0 ? p.y0 : Y0, y1 = p.y1 < Y0 + 31 ? p.y1 : Y0 + 31;
			mdl_walk w;
			mdl_att a;
			mdl_walk_start(&w, &p, X0, y0);
			mdl_att_start(&a, &p, X0, Y0);
			u32 cov[32] = {}, nb = 0;
			for (s32 y = y0; y <= y1; y++, mdl_walk_next(&w))
			{
				u32 lz[32], in = mdl_walk_row(&w, &p, lz);
				for (s32 x = p.x0 > X0 ? p.x0 : X0; x <= p.x1 && x < X0 + 32; x++)
				{
					s32 ev[3];
					gx_px_edges(&p, x, y, ev);
					bool c = gx_px_in(&p, ev);
					nb += c != (in >> (x & 31) & 1) || (c && lz[x & 31] != gx_px_z(&p, x, y));
					cov[y & 31] |= (u32)c << (x & 31);
				}
			}
			for (u32 i = 0; i < 256; i++)
			{
				u32 qx = i & 15, qy = i >> 4, m = (cov[qy * 2] >> (qx * 2) & 3) | (cov[qy * 2 + 1] >> (qx * 2) & 3) << 2;
				if (!m)
					continue;
				gx_quad q;
				mdl_att_quad(&a, &p, qx, qy, m, &q);
				u32 zf[6];
				gx_px_zf(&p, X0 + (s32)qx * 2, Y0 + (s32)qy * 2, zf);
				nb += memcmp(zf, q.zf, sizeof(zf)) != 0;
				for (u32 k = 0; k < 4; k++)
				{
					s32 x = X0 + (s32)(qx * 2 + GX_QUAD_PX(k)), y = Y0 + (s32)(qy * 2 + GX_QUAD_PY(k)), tc[2];
					su_px += m >> k & 1;
					nb += (m >> k & 1) && q.z[k] != gx_px_z(&p, x, y);
					for (u32 c = 0; c < rs.ncol * 4; c++)
						nb += q.clr[c >> 2][k][c & 3] != gx_px_color(&p, c >> 2, c & 3, x, y);
					for (u32 c = 0; c < rs.ntex; c++)
					{
						gx_px_tc(&p, c, x, y, tc);
						nb += memcmp(tc, q.tc[c][k], 8) != 0;
					}
				}
			}
			if (nb)
			{
				snprintf(e, sizeof(e), "planes iter %u : tile %d,%d : %u values differ", it, X0, Y0, nb);
				fail(e);
			}
		}
	}
	if (mdl_ms.wide)
		fail("an operand didn't fit its multiplier");
}

//the products of one triangle , one prim in a tile , one pixel , by what it has
void mdl_mults()
{
	static const char* nm[] = { "no attributes", "1 color", "1 texcoord , w equal", "1 texcoord , divide" };
	printf("products (18x18 + 27x27) : setup unit , isp start a tile , tsp start a tile , a textured pixel's divide\n");
	for (u32 i = 0; i < 4; i++)
	{
		gx_tri t;
		gx_rs rs;
		memset(&t, 0, sizeof(t));
		memset(&rs, 0, sizeof(rs));
		rs.sc_x1 = rs.sc_y1 = 31;
		rs.ncol = i == 1;
		rs.ntex = i >= 2;
		rs.tcs[0][0] = rs.tcs[0][1] = 64;
		for (u32 k = 0; k < 3; k++)
		{
			t.v[k].x = k == 1 ? 384 : 0;
			t.v[k].y = k == 2 ? 384 : 0;
			t.v[k].w = i == 3 ? (f32)(1 + k) : 1;
			t.v[k].tex[0][0] = (f32)(k + 1) * 0.3f;
			t.v[k].tex[0][1] = (f32)(k + 1) * 0.7f;
			t.v[k].tex[0][2] = 1;
		}
		memset(&mdl_ms, 0, sizeof(mdl_ms));
		gx_prim p;
		mdl_walk w;
		mdl_att a;
		gx_quad q;
		mdl_su_prim(&rs, &t, &p);
		mdl_walk_start(&w, &p, 0, 0);
		mdl_att_start(&a, &p, 0, 0);
		mdl_att_quad(&a, &p, 0, 0, 15, &q);
		u64 s[2] = {};
		for (u32 u = MU_SU; u <= MU_SU_TP; u++)
			for (u32 k = 0; k < 2; k++)
				s[k] += mdl_ms.n[u][k];
		printf("  %-22s setup %3llu + %3llu , isp %llu + %llu , tsp %llu + %llu , pixel %llu + %llu\n", nm[i], (unsigned long long)s[0],
		       (unsigned long long)s[1], (unsigned long long)mdl_ms.n[MU_ISP][0], (unsigned long long)mdl_ms.n[MU_ISP][1],
		       (unsigned long long)mdl_ms.n[MU_ATT][0], (unsigned long long)mdl_ms.n[MU_ATT][1],
		       (unsigned long long)mdl_ms.n[MU_DIV][0] / 4, (unsigned long long)mdl_ms.n[MU_DIV][1] / 4);
	}
}

//pe : random pe / fog state , dst words and tev outputs , one quad
static u8 pe_c[4][4];
static u32 pe_z[4], pe_zf;

static void pe_hook(const gx_quad* in, gx_quad_out* out)
{
	memcpy(out->c, pe_c, sizeof(pe_c));
	memcpy(out->z, pe_z, sizeof(pe_z));
	out->zf = pe_zf;
	out->mask = in->mask;
}

static void fuzz_pe(mdl* m, u32 iters)
{
	sw_shade_hook = pe_hook;
	for (u32 it = 0; it < iters; it++)
	{
		gx_snap st;
		memset(&st, 0, sizeof(st));
		u32 fmt = rn(3);
		st.bp[BP_PE_CTRL] = fmt;
		st.bp[BP_ZMODE] = 0;
		st.bp[BP_BLEND] = rnd() & 0xFFFF;
		st.bp[BP_CONST_ALPHA] = rnd() & 0x1FF;
		st.bp[BP_FIELD_MASK] = 3;
		st.bp[BP_SCISSOR_OFS] = rnd() & 0xFFFFF;
		st.bp[BP_SCISSOR_TL] = 0;
		st.bp[BP_SCISSOR_BR] = 0x7FF7FF;
		for (u32 r = 0xE8; r <= 0xF2; r++)
			st.bp[r] = rnd() & 0xFFFFFF;
		if (rn(2))
			st.bp[0xF1] &= ~(7u << 21);//fog off
		st.seq = it + 1;
		sw_pe_setup(&st);
		sw_raster_setup(&st);
		mdl_state s;
		memset(&s, 0, sizeof(s));
		mdl_pe_setup(&s, &st);
		s.wmask = gv_wmask(st.bp[BP_PE_CTRL], st.bp[BP_BLEND]);
		gx_quad q;
		memset(&q, 0, sizeof(q));
		q.x = (s32)rn(320) * 2;
		q.y = (s32)rn(264) * 2;
		q.mask = 15;
		m->tile = (u32)(q.y >> 5) * MDL_TX + (u32)(q.x >> 5);
		for (u32 i = 0; i < 4; i++)
		{
			u32 x = (u32)q.x + GX_QUAD_PX(i), y = (u32)q.y + GX_QUAD_PY(i), d = rnd() & 0xFFFFFF;
			sw_efb[y * SW_EFB_W + x] = d;
			m->tb_c[(y & 31) * 32 + (x & 31)] = d;
			for (u32 c = 0; c < 4; c++)
				pe_c[i][c] = (u8)(rn(4) ? rnd() : rn(2) * 255);
			pe_z[i] = rnd() & 0xFFFFFF;
		}
		pe_zf = rn(2) ? rnd() & 0xFFFFFF : (st.bp[0xEF] >> (st.bp[0xF0] & 31)) + rn(64);
		sw_pe_quad(&q);
		u32 f = s.fog.type ? gx_fog_factor(&s.fog, q.x, s.ofs_x, pe_zf) : 0;
		for (u32 i = 0; i < 4; i++)
		{
			u32 x = (u32)q.x + GX_QUAD_PX(i), y = (u32)q.y + GX_QUAD_PY(i);
			mdl_pe_px(m, &s, x, y, pe_c[i], f);
			u32 a = sw_efb[y * SW_EFB_W + x], b = m->tb_c[(y & 31) * 32 + (x & 31)];
			if (a != b)
			{
				char e[160];
				snprintf(e, sizeof(e), "pe iter %u : blend %04X fmt %u const %03X fog %06X px %u : sw %06X model %06X", it, st.bp[BP_BLEND], fmt,
				         st.bp[BP_CONST_ALPHA], st.bp[0xF1], i, a, b);
				fail(e);
				break;
			}
		}
	}
	sw_shade_hook = 0;
}

//copies : random efb (some model tiles w/ pending clears , the sw efb the same) and copy registers
static void fuzz_copy(mdl* m, u32 iters)
{
	u32 rsz = (u32)m->ram.size();
	for (u32 it = 0; it < iters; it++)
	{
		if (it % 16 == 0)
		{
			for (u32 t = 0; t < MDL_TILES; t++)
			{
				mdl_tst* ts = &m->ts[t];
				memset(ts, 0, sizeof(*ts));
				for (u32 i = 0; i < 1024; i++)
				{
					m->sd_c[t][i] = rnd() & 0xFFFFFF;
					m->sd_z[t][i] = rnd() & 0xFFFFFF;
				}
				if (!rn(4))
				{
					ts->cpend = true;
					ts->cmask = rn(2) ? 0xFFFFFF : rnd() & 0xFFFFFF;
					ts->cval = rnd() & ts->cmask;
				}
				if (!rn(4))
				{
					ts->zpend = true;
					ts->zval = rnd() & 0xFFFFFF;
				}
			}
			for (u32 y = 0; y < SW_EFB_H; y++)
				for (u32 x = 0; x < SW_EFB_W; x++)
				{
					sw_efb[y * SW_EFB_W + x] = mdl_efb_rd(m, x, y, false);
					SW_EFB_Z[y * SW_EFB_W + x] = mdl_efb_rd(m, x, y, true);
				}
		}
		gx_snap st;
		memset(&st, 0, sizeof(st));
		u32 x0 = rn(8) ? rn(640) : rn(1024), y0 = rn(8) ? rn(528) : rn(1024);
		u32 w = rn(4) ? 1 + rn(64) : 1 + rn(rn(2) ? 640 : 1024), h = rn(4) ? 1 + rn(64) : 1 + rn(rn(2) ? 528 : 1024);
		u32 dst = rn(8) ? rn(rsz) & ~31u : rsz - (rn(256) << 5);
		st.bp[BP_COPY_SRC] = x0 | y0 << 10;
		st.bp[BP_COPY_SIZE] = (w - 1) | (h - 1) << 10;
		st.bp[BP_COPY_DST] = dst >> 5;
		st.bp[BP_COPY_STRIDE] = rn(4) ? (w * 4 + 31) / 32 + rn(4) : rn(0x400);
		st.bp[BP_COPY_YSCALE] = rnd() & 0x1FF;
		st.bp[BP_CLEAR_AR] = rnd() & 0xFFFF;
		st.bp[BP_CLEAR_GB] = rnd() & 0xFFFF;
		st.bp[BP_CLEAR_Z] = rnd() & 0xFFFFFF;
		if (rn(3))
		{
			st.bp[BP_COPY_FILTER0] = rnd() & 0xFFFFFF;
			st.bp[BP_COPY_FILTER1] = rnd() & 0x3FFFF;
		}
		else
		{
			st.bp[BP_COPY_FILTER0] = 21 << 12 | 22 << 18;
			st.bp[BP_COPY_FILTER1] = 21;
		}
		st.bp[BP_PE_CTRL] = rn(4);
		st.bp[BP_BLEND] = rnd() & 0x18;
		st.bp[BP_ZMODE] = rnd() & 0x10;
		st.bp[BP_COPY] = rnd() & 0x1CFFB;
		sw_copy(&st);
		mdl_copy(m, &st);
		//guest ram around the destination , the efb
		u32 nb = 0;
		for (u32 a = 0; a < rsz; a++)
			if (g_r8(a) != m->ram[a])
			{
				nb++;
				m->ram[a] = g_r8(a);
			}
		u32 ne = 0;
		for (u32 y = 0; y < SW_EFB_H; y++)
			for (u32 x = 0; x < SW_EFB_W; x++)
				ne += sw_efb[y * SW_EFB_W + x] != mdl_efb_rd(m, x, y, false) || SW_EFB_Z[y * SW_EFB_W + x] != mdl_efb_rd(m, x, y, true);
		if (nb || ne)
		{
			char e[200];
			snprintf(e, sizeof(e), "copy iter %u : src %u,%u size %ux%u dst %08X copy %04X pe_ctrl %u : %u ram bytes , %u efb pixels differ", it, x0, y0,
			         w, h, dst, st.bp[BP_COPY], st.bp[BP_PE_CTRL], nb, ne);
			fail(e);
			//resync to the sw efb
			for (u32 y = 0; y < SW_EFB_H; y++)
				for (u32 x = 0; x < SW_EFB_W; x++)
				{
					u32 t = (y >> 5) * MDL_TX + (x >> 5), i = (y & 31) * 32 + (x & 31);
					m->sd_c[t][i] = sw_efb[y * SW_EFB_W + x];
					m->sd_z[t][i] = SW_EFB_Z[y * SW_EFB_W + x];
				}
			for (u32 t = 0; t < MDL_TILES; t++)
				m->ts[t].cpend = m->ts[t].zpend = false;
		}
	}
}

u32 mdl_fuzz(u32 iters, u32 seed, bool verbose)
{
	fz_verbose = verbose;
	rs = 0x9E3779B97F4A7C15ull ^ seed;
	fuzz_su(iters * 50);
	u32 fs = fails;
	printf("gx_model fuzz: setup : %u triangles , %u pixels\n", su_tri, su_px);
	gc_config_init(&gc_cfg);
	gc_cfg.gx_inline = true;
	gc_set_cpu_core(GC_CPU_INTERPRETER);
	if (!gc_init())
	{
		printf("gx_model fuzz: gc_init failed\n");
		return 1;
	}
	gc_reset(0x80003100);
	mdl_cfg cfg;
	mdl_cfg_default(&cfg);
	cfg.tex_kb = 4;//small : evictions inside a quad too
	cfg.tex_ways = 2;
	mdl* m = new mdl;
	mdl_init(m, &cfg, RAM_SIZE);
	for (u32 a = 0; a < RAM_SIZE; a++)
	{
		u8 v = (u8)rnd();
		g_w8(a, v);
		m->ram[a] = v;
	}
	for (u32 i = 0; i < TEX_TMEM_SIZE / 4; i++)
	{
		u32 v = rnd() ^ rnd() << 16;
		tex_tmem[i] = v;
		for (u32 k = 0; k < 4; k++)
			m->tmem[i * 4 + k] = (u8)(v >> (24 - k * 8));
	}
	tex_ctx* tx = tex_create();
	fuzz_tex(m, tx, iters);
	tex_destroy(tx);
	u32 ft = fails - fs;
	fuzz_pe(m, iters * 16);
	u32 fp = fails - fs - ft;
	fuzz_copy(m, iters / 4 ? iters / 4 : 1);
	u32 fc = fails - fs - ft - fp;
	printf("gx_model fuzz: %u iterations , seed %u : setup %u , texture %u , pe %u , copy %u : %u failures\n", iters, seed, fs, ft, fp, fc, fails);
	mdl_term(m);
	delete m;
	gc_term();
	return fails;
}
