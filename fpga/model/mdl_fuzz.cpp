//differential fuzz (gx_model --fuzz n) : the model's texture unit , pe and copy unit against the sw renderer's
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
				bs <<= 7, bt <<= 7;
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

//pe : random pe / fog state , dst words and tev outputs , one quad
static u8 pe_c[4][4];
static u32 pe_z[4];

static void pe_hook(const gx_quad* in, gx_quad_out* out)
{
	memcpy(out->c, pe_c, sizeof(pe_c));
	memcpy(out->z, pe_z, sizeof(pe_z));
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
		sw_pe_quad(&q);
		for (u32 i = 0; i < 4; i++)
		{
			u32 x = (u32)q.x + GX_QUAD_PX(i), y = (u32)q.y + GX_QUAD_PY(i);
			mdl_pe_px(m, &s, x, y, pe_c[i], pe_z[i]);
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
		st.bp[BP_COPY] = rnd() & 0xCFFB;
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
	u32 ft = fails;
	fuzz_pe(m, iters * 16);
	u32 fp = fails - ft;
	fuzz_copy(m, iters / 4 ? iters / 4 : 1);
	u32 fc = fails - ft - fp;
	printf("gx_model fuzz: %u iterations , seed %u : texture %u , pe %u , copy %u : %u failures\n", iters, seed, ft, fp, fc, fails);
	mdl_term(m);
	delete m;
	gc_term();
	return fails;
}
