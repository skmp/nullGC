//sw renderer trace (sw_trace.h , format in docs/fpga/TRACE.md)
//
//recording window : xfb copies count frames , recording starts after skip of them and stops after count
//more (0 : to the end) ; the state is sent again when recording starts
//threads : the gx thread (or the cpu thread w/ --gx-inline) ; peek/poke come from the cpu thread while the gx
//side is idle (backend.h) , so one writer at a time
#include "sw_int.h"
#include "sw_trace.h"
#include "gc/gx/gx_cp.h"
#include "gc/pe/pe.h"

bool sw_trc;

static FILE* t_f;
static u8 t_buf[1 << 20];
static u32 t_n;
static bool t_open;
static u32 t_skip, t_count, t_xfb;
static bool t_st_ok;
static u32 t_st_seq, t_st_id;
static u32 t_draw;
static tev_fetch t_plan[TEV_FETCH_MAX];
static u32 t_nplan;
static u32 t_cnt[GXT_NTYPES];
static u64 t_taps;

//the fetches of the quad being shaded : header word + taps each
static u32 t_fq[TEV_FETCH_MAX * 34];
static u32 t_fqn, t_slot;

static void flush()
{
	if (t_n && fwrite(t_buf, 1, t_n, t_f) != t_n)
		EMUWARN("gx trace: write failed");
	t_n = 0;
}

static INLINE void put(u32 v)
{
	u8* p = t_buf + t_n;
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
	t_n += 4;
}

//record header , room for n more words
static void rec(u32 type, u32 n)
{
	if (t_n + (n + 1) * 4 > sizeof(t_buf))
		flush();
	put(type | n << 8);
	t_cnt[type]++;
}

static void rec_w(u32 type, const u32* w, u32 n)
{
	rec(type, n);
	for (u32 i = 0; i < n; i++)
		put(w[i]);
}

//recording iff the window holds the current frame
static void window()
{
	bool on = t_open && t_xfb >= t_skip && (!t_count || t_xfb < t_skip + t_count);
	if (on && !sw_trc)
		t_st_ok = false;
	sw_trc = on;
}

static void trc_sample(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	tex_sample(t, map, st, mask, out);
	if (!sw_trc || t_slot >= TEV_FETCH_MAX)
		return;
	u32 slot = t_slot++;
	tex_taps tp;
	tex_taps_get(t, map, st, mask, &tp);
	u32 fl = (tp.flags & TEX_TAP_LIN ? GXT_F_LIN : 0) | (tp.flags & TEX_TAP_TRI ? GXT_F_TRI : 0) | (tp.flags & TEX_TAP_TMEM ? GXT_F_TMEM : 0) | (tp.flags & TEX_TAP_NONE ? GXT_F_NONE : 0);
	if (slot < t_nplan)
		fl |= (t_plan[slot].ind ? GXT_F_IND : 0) | (t_plan[slot].dep ? GXT_F_DEP : 0);
	t_fq[t_fqn++] = tp.n;
	t_fq[t_fqn++] = slot | (map & 7) << 5 | (mask & 15) << 8 | (tp.l0 & 15) << 12 | fl << 16 | (tp.fmt & 15) << 24;
	for (u32 i = 0; i < tp.n; i++)
		t_fq[t_fqn++] = tp.a[i];
	t_taps += tp.n;
}

//pe raises (the gx side , right after the SYNC) and the cpu's reads / acks (the gx side idle : a pe access
//syncs first)
static_assert(GXT_PE_FINISH == PE_OBS_FINISH && GXT_PE_TOKEN_INT == PE_OBS_TOKEN_INT && GXT_PE_WR_ISR == PE_OBS_WR_ISR, "pe obs");
static void trc_pe(u32 ev, u32 v)
{
	if (!sw_trc)
		return;
	u32 w[2] = { ev, v };
	rec_w(GXT_PE, w, 2);
}

void sw_trc_open(const char* file, u32 skip, u32 count)
{
	t_f = fopen(file, "wb");
	if (!t_f)
	{
		EMUWARN("gx trace: can't open %s", file);
		return;
	}
	t_open = true;
	t_skip = skip;
	t_count = count;
	t_xfb = 0;
	t_n = 0;
	memset(t_cnt, 0, sizeof(t_cnt));
	t_taps = 0;
	put(GXT_MAGIC);
	put(GXT_VERSION);
	put(SW_EFB_W);
	put(SW_EFB_H);
	put(GX_TILE);
	put(0);
	tev_set_sampler(sw_tev, trc_sample);
	pe_obs = trc_pe;
	window();
}

void sw_trc_close()
{
	if (!t_open)
		return;
	rec(GXT_END, GXT_END + 4);
	for (u32 i = 0; i <= GXT_END; i++)
		put(t_cnt[i]);
	put((u32)t_taps);
	put((u32)(t_taps >> 32));
	put(t_cnt[GXT_PE]);
	flush();
	fclose(t_f);
	t_f = 0;
	t_open = false;
	sw_trc = false;
	pe_obs = 0;
	tev_set_sampler(sw_tev, 0);
}

static void state(const gx_snap* st)
{
	const u32* bp = st->bp;
	const sw_pe_t& p = sw_ds0.pe;
	u32 w[16 + TEV_FETCH_MAX + 1 + 8 * 7];
	u32 n = 0;
	w[n++] = ++t_st_id;
	w[n++] = st->seq;
	static const u32 regs[12] = { BP_GENMODE, BP_PE_CTRL, BP_ZMODE, BP_BLEND, BP_CONST_ALPHA, BP_ALPHA_TEST,
	                              BP_ZTEX1, BP_FIELD_MASK, BP_FOG0 + 3, BP_SCISSOR_TL, BP_SCISSOR_BR, BP_SCISSOR_OFS };
	for (u32 i = 0; i < 12; i++)
		w[n++] = bp[regs[i]];
	u32 fl = (p.zen ? GXT_S_ZEN : 0) | (p.zupd ? GXT_S_ZUPD : 0) | (p.early ? GXT_S_EARLY : 0) | (p.blend ? GXT_S_BLEND : 0) | (p.logic ? GXT_S_LOGIC : 0) | ((bp[BP_BLEND] >> 3) & 1 ? GXT_S_CUPD : 0) | ((bp[BP_BLEND] >> 4) & 1 ? GXT_S_AUPD : 0) | (p.dsta ? GXT_S_DSTA : 0) | (p.dither ? GXT_S_DITHER : 0) | (p.fog.type ? GXT_S_FOG : 0) | (tev_atest_kills(sw_tev) ? GXT_S_AKILL : 0) | ((bp[BP_ZTEX1] >> 2) & 3 ? GXT_S_ZTEX : 0);
	w[n++] = fl;
	t_nplan = tev_fetch_plan(sw_tev, t_plan);
	u32 ntev = ((bp[BP_GENMODE] >> 10) & 15) + 1, nind = (bp[BP_GENMODE] >> 16) & 7;
	w[n++] = p.zfunc | p.fmt << 4 | ntev << 8 | nind << 13 | t_nplan << 16;
	u32 maps = 0;
	for (u32 i = 0; i < t_nplan; i++)
	{
		const tev_fetch* f = &t_plan[i];
		w[n++] = f->idx | f->ind << 4 | f->dep << 5 | f->map << 8 | f->coord << 12 | f->bt << 16;
		maps |= 1 << f->map;
	}
	w[n++] = maps;
	for (u32 m = 0; m < 8; m++)
	{
		if (!(maps >> m & 1))
			continue;
		tex_map_src s;
		bool ok = tex_map_get(sw_tex, m, &s);
		w[n++] = s.fmt | (ok ? 1 : 0) << 4 | (s.tmem ? 1 : 0) << 5 | s.nlev << 8;
		w[n++] = s.w | s.h << 16;
		w[n++] = s.a;
		w[n++] = s.b;
		w[n++] = s.tlut;
		w[n++] = bp[BP_TX(BP_TX_MODE0, m)];
		w[n++] = bp[BP_TX(BP_TX_MODE1, m)];
	}
	rec_w(GXT_STATE, w, n);
	t_st_seq = st->seq;
	t_st_ok = true;
}

void sw_trc_draw(const gx_snap* st, u32 ntri)
{
	t_draw++;
	if (!t_st_ok || st->seq != t_st_seq)
		state(st);
	u32 w[3] = { t_draw, t_st_id, ntri };
	rec_w(GXT_DRAW, w, 3);
}

void sw_trc_tile(u32 tile, u32 nprim, u32 batch)
{
	u32 w[3] = { tile, nprim, batch };
	rec_w(GXT_TILE, w, 3);
}

void sw_trc_prim(u32 id, const gx_prim* p, s32 tx0, s32 ty0, s32 tx1, s32 ty1)
{
	s32 x0 = p->x0 > tx0 ? p->x0 : tx0, x1 = p->x1 < tx1 ? p->x1 : tx1;
	s32 y0 = p->y0 > ty0 ? p->y0 : ty0, y1 = p->y1 < ty1 ? p->y1 : ty1;
	u32 w[4] = { id, ((u32)x0 & 0xFFFF) | (u32)y0 << 16, ((u32)x1 & 0xFFFF) | (u32)y1 << 16, (u32)(p->e[0] + p->e[1] + p->e[2]) };
	rec_w(GXT_PRIM, w, 4);
}

void sw_trc_quad(gx_quad* q)
{
	u32 x = (u32)q->x, y = (u32)q->y, cov = q->mask;
	u32 m[4];
	t_fqn = 0;
	t_slot = 0;
	sw_pe_quad_t(q, m);
	u32 nf = t_slot;
	u32 w[2] = { (x & 0xFFFF) | y << 16, cov | m[0] << 4 | m[1] << 8 | m[2] << 12 | m[3] << 16 | nf << 24 };
	rec_w(GXT_QUAD, w, 2);
	u32 i = 0;
	while (i < t_fqn)
	{
		u32 n = t_fq[i];
		rec_w(GXT_FETCH, t_fq + i + 1, n + 1);
		i += n + 2;
	}
}

void sw_trc_op(const gx_snap* st, u32 reg)
{
	if (!t_open)
		return;
	const u32* bp = st->bp;
	switch (reg)
	{
	case BP_COPY: {
		bool xfb = (bp[BP_COPY] >> 14) & 1;
		if (sw_trc)
		{
			u32 w[16] = { t_xfb, bp[BP_COPY], bp[BP_COPY_SRC], bp[BP_COPY_SIZE], bp[BP_COPY_DST], bp[BP_COPY_STRIDE],
			              bp[BP_COPY_YSCALE], bp[BP_CLEAR_AR], bp[BP_CLEAR_GB], bp[BP_CLEAR_Z], bp[BP_PE_CTRL], bp[BP_ZMODE],
			              bp[BP_BLEND], (bp[BP_COPY_SRC] & 0x3FF) | ((bp[BP_COPY_SRC] >> 10) & 0x3FF) << 16,
			              ((bp[BP_COPY_SIZE] & 0x3FF) + 1) | (((bp[BP_COPY_SIZE] >> 10) & 0x3FF) + 1) << 16,
			              (bp[BP_COPY_DST] << 5) & GX_PA_MASK };
			rec_w(GXT_COPY, w, 16);
		}
		if (xfb)
		{
			t_xfb++;
			window();
		}
		break;
	}
	case BP_PRELOAD: {
		if (!sw_trc)
			break;
		u32 v = bp[BP_PRELOAD], cnt = v & 0x7FFF, ty = (v >> 15) & 3;
		u32 w[6] = { (bp[BP_PRELOAD_ADDR] & 0xFFFFFF) << 5, (bp[BP_PRELOAD_EVEN] & 0x7FFF) << 5,
		             (bp[BP_PRELOAD_ODD] & 0x7FFF) << 5, cnt, ty, cnt * (ty == 3 ? 64 : 32) };
		rec_w(GXT_PRELOAD, w, 6);
		break;
	}
	case BP_TLUT_LOAD: {
		if (!sw_trc)
			break;
		//ram bytes read : ((n - 1) & 0x3FF) + 1 lines , none for n 0 (tex_tlut_load)
		u32 v = bp[BP_TLUT_LOAD], n = (v >> 10) & 0x7FF;
		u32 w[3] = { (bp[BP_TLUT_ADDR] & 0xFFFFFF) << 5, 0x80000 + ((v & 0x3FF) << 9), n ? (((n - 1) & 0x3FF) + 1) * 32 : 0 };
		rec_w(GXT_TLUT, w, 3);
		break;
	}
	case BP_TEX_INVAL:
		if (sw_trc)
			rec_w(GXT_INVAL, &bp[BP_TEX_INVAL], 1);
		break;
	}
}

void sw_trc_sync()
{
	rec(GXT_SYNC, 0);
}

void sw_trc_efb(u32 x, u32 y, bool z, bool w, u32 v)
{
	u32 r[3] = { (x & 0xFFFF) | y << 16, (z ? 1u : 0) | (w ? 2u : 0), v };
	rec_w(GXT_EFB, r, 3);
}

void sw_trc_reset()
{
	t_st_ok = false;
	if (sw_trc)
		rec(GXT_RESET, 0);
}
