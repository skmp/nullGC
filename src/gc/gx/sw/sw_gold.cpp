//golden vectors (sw_gold.h , format docs/fpga/GOLDEN.md) : the arm half of docs/fpga/COMMANDS.md run next to the
//sw renderer , plus what the fpga must give back
//
//arm side : every draw is set up again here (gx_prim_setup , the same bits the renderer uses) , packed into the
//open segment's prim arena , binned into per tile chunk chains ; state headers / groups go to the state arena
//(a group only when its words changed) . barriers close the segment : COPY (w/ the ZDEAD hint when it
//clears z) , sync (FENCE) , peek/poke (FENCE) , a TMEM load when the segment sampled a preloaded or ci map
//(the conservative rule of COMMANDS.md 7.4) ; TEX_INVAL and other TMEM loads are hoisted (written at once ,
//ahead of the open segment) ; a draw that doesn't fit the arenas closes the segment first
//
//guest ram : the model starts w/o guest ram , GV_MEM records give it the bytes the commands read , diffed
//against what it already has (whole 32 byte lines) : ram textures when the sw cache decodes them (the bytes
//the renderer used) , tmem load sources , and copy destinations before the copy (so the expected bytes of
//the whole destination range are comparable) . texture images the cache decoded before recording started
//are sent from the bytes they were decoded from . a ram line a texture still cached (or used by the open
//segment) was read from that changes later marks segments GV_SI_INEXACT (COMMANDS.md 10.4)
//
//expected : the efb tiles of every segment right after it (the sw efb then , every draw of the segment done) ,
//the copy destination after a COPY , the tiles a clear touched , the tmem a load wrote , every tile at the end
//threads : the gx thread , peek/poke from the cpu thread while the gx side is idle (backend.h)
#include "sw_int.h"
#include "sw_gold.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/tex/tex_int.h"
#include "gc/mem/gmem.h"

bool sw_gold;

static FILE* g_f;
static u8 g_buf[1 << 20];
static u32 g_n;
static bool g_rec, g_done;
static u32 g_skip, g_count, g_xfb;
static u32 g_tot[GV_END_N];

//guest ram the model has : bytes , a bit per 32 byte line it was sent
static u8* g_shadow;
static u8* g_sent;
//ram ranges of the textures in the sw cache (decoded since the last invalidate) , and those invalidated while
//the open segment used them
struct g_range
{
	u32 lo, hi;
};
static g_range* g_live;
static u32 g_nlive, g_clive;
static g_range* g_dead;
static u32 g_ndead, g_cdead;
static bool g_stale;

//growable word arrays
struct g_words
{
	u32* w;
	u32 n, cap;
};
static void w_need(g_words* a, u32 n)
{
	if (a->n + n <= a->cap)
		return;
	u32 c = (a->n + n) * 2 + 1024;
	u32* m = (u32*)realloc(a->w, c * 4);
	if (!m)
	{
		EMUWARN("gx golden: out of memory");
		abort();
	}
	a->w = m;
	a->cap = c;
}
static INLINE void w_put(g_words* a, u32 v)
{
	w_need(a, 1);
	a->w[a->n++] = v;
}

//the open segment
static g_words s_prim, s_state, s_list[GV_TILES];
static u32 s_set, s_id, s_flags, s_nprim, s_ndraw, s_nref, s_nchunk, s_nstate;
//state dedup in the state arena : the last header (st->seq) and the last group of each kind
static bool s_hdr_ok;
static u32 s_hdr_seq, s_hdr_ofs;
static u32 s_grp[4][GV_TEVC_WORDS];//the largest group
static u32 s_grp_ofs[4];
static bool s_grp_ok[4];
static u32 s_fence;
static gx_prim* g_tmp;
static u32 g_ntmp;

//output
static void flush()
{
	if (g_n && fwrite(g_buf, 1, g_n, g_f) != g_n)
		EMUWARN("gx golden: write failed");
	g_n = 0;
}

static INLINE void put(u32 v)
{
	if (g_n + 4 > sizeof(g_buf))
		flush();
	u8* p = g_buf + g_n;
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
	g_n += 4;
}

static void put_bytes(const u8* b, u32 n)
{
	for (u32 i = 0; i < n; i += 4)
	{
		u32 v = 0;
		for (u32 k = 0; k < 4 && i + k < n; k++)
			v |= (u32)b[i + k] << (k * 8);
		put(v);
	}
}

static void rec(u32 type, u32 flags, u32 n)
{
	put(type << 24 | flags);
	put(n);
	g_tot[GV_END_RECORDS]++;
}

//guest ram line (32 bytes , guest order)
static void ram_line(u32 pa, u8* o)
{
	for (u32 i = 0; i < 8; i++)
	{
		u32 v = g_r32(pa + i * 4);
		o[i * 4] = (u8)(v >> 24);
		o[i * 4 + 1] = (u8)(v >> 16);
		o[i * 4 + 2] = (u8)(v >> 8);
		o[i * 4 + 3] = (u8)v;
	}
}

static INLINE bool sent(u32 l)
{
	return g_sent[l >> 3] >> (l & 7) & 1;
}

static bool overlaps(const g_range* r, u32 n, u32 lo, u32 hi)
{
	for (u32 i = 0; i < n; i++)
		if (r[i].lo < hi && lo < r[i].hi)
			return true;
	return false;
}

static void range_add(g_range** r, u32* n, u32* cap, u32 lo, u32 hi)
{
	for (u32 i = 0; i < *n; i++)
		if ((*r)[i].lo == lo && (*r)[i].hi == hi)
			return;
	if (*n == *cap)
	{
		u32 c = *cap * 2 + 64;
		g_range* m = (g_range*)realloc(*r, c * sizeof(g_range));
		if (!m)
			return;
		*r = m;
		*cap = c;
	}
	(*r)[(*n)++] = { lo, hi };
}

//[lo , hi) clipped to ram , line aligned
static bool clip(u32* lo, u32* hi)
{
	if (*hi > RAM_SIZE)
		*hi = RAM_SIZE;
	if (*lo >= *hi)
		return false;
	*lo &= ~31u;
	*hi = (*hi + 31) & ~31u;
	return true;
}

static void mem_rec(u32 pa, u32 n)
{
	rec(GV_MEM, 0, 2 + n / 4);
	put(pa);
	put(n);
	put_bytes(g_shadow + pa, n);
}

//sends the lines of [lo , hi) the model doesn't have (or has older bytes of) , from guest ram now
static void mem_sync(u32 lo, u32 hi)
{
	if (!clip(&lo, &hi))
		return;
	u32 run = 0, rn = 0;
	for (u32 pa = lo; pa < hi; pa += 32)
	{
		u8 b[32];
		ram_line(pa, b);
		u32 l = pa >> 5;
		bool was = sent(l);
		if (was && !memcmp(g_shadow + pa, b, 32))
		{
			if (rn)
				mem_rec(run, rn);
			rn = 0;
			continue;
		}
		if (was)
		{
			//a line a texture was read from changed
			if (overlaps(g_live, g_nlive, pa, pa + 32))
			{
				g_stale = true;
				s_flags |= GV_SI_INEXACT;
			}
			if (overlaps(g_dead, g_ndead, pa, pa + 32))
				s_flags |= GV_SI_INEXACT;
		}
		memcpy(g_shadow + pa, b, 32);
		g_sent[l >> 3] |= (u8)(1 << (l & 7));
		if (!rn)
			run = pa;
		rn += 32;
	}
	if (rn)
		mem_rec(run, rn);
}

//the sw cache decoded a ram texture from [lo , hi)
static void tex_read(u32 lo, u32 hi)
{
	if (!g_rec)
	{
		//not recording : keep the bytes it used , sent when recording starts
		u32 a = lo, b = hi;
		if (clip(&a, &b))
			for (u32 pa = a; pa < b; pa += 32)
				ram_line(pa, g_shadow + pa);
	}
	else
		mem_sync(lo, hi);
	range_add(&g_live, &g_nlive, &g_clive, lo, hi);
}

//efb tile t -> 1024 color then 1024 z words
static void put_tile(u32 t)
{
	u32 x0 = (t % GV_TILES_X) * 32, y0 = (t / GV_TILES_X) * 32;
	for (u32 p = 0; p < 2; p++)
		for (u32 y = 0; y < 32; y++)
			for (u32 x = 0; x < 32; x++)
				put(y0 + y < SW_EFB_H ? sw_efb[p * SW_EFB_PIX + (y0 + y) * SW_EFB_W + x0 + x] : 0);
}

//expected tiles : those in list (n) , flags per tile in fl (0 : none)
static void check_tiles(u32 kind, const u16* list, const u8* fl, u32 n)
{
	rec(GV_CHECK_TILES, kind, 1 + n * 2049);
	put(n);
	for (u32 i = 0; i < n; i++)
	{
		put(list[i] | (fl ? fl[i] : 0) << 16);
		put_tile(list[i]);
	}
}

static bool g_unfenced;

static void cmd(const u32* w, u32 n)
{
	g_unfenced = w[0] >> 24 != GV_OP_FENCE;
	rec(GV_CMD, 0, n);
	for (u32 i = 0; i < n; i++)
		put(w[i]);
}

static void cmd1(u32 op, u32 flags, u32 v)
{
	u32 w[2] = { GV_CMD_HDR(op, flags, 1), v };
	cmd(w, 2);
}

//the open segment

static void seg_clear()
{
	s_prim.n = s_state.n = 0;
	for (u32 t = 0; t < GV_TILES; t++)
		s_list[t].n = 0;
	s_flags = s_nprim = s_ndraw = s_nref = s_nchunk = s_nstate = 0;
	s_hdr_ok = false;
	memset(s_grp_ok, 0, sizeof(s_grp_ok));
	g_ndead = 0;
}

static void ddr_rec(u32 phys, const u32* w, u32 n)
{
	rec(GV_DDR, 0, 2 + n);
	put(phys);
	put(n * 4);
	for (u32 i = 0; i < n; i++)
		put(w[i]);
}

//closes the open segment : SEGMENT (+ its arenas) , then the expected tiles . zr : the ZDEAD rect (x0 y0 x1 y1 ,
//efb clamped) or 0
static void seg_close(const s32* zr)
{
	if (!s_nprim)
	{
		seg_clear();
		return;
	}
	if (g_stale)
		s_flags |= GV_SI_INEXACT;
	//tile table + chunk chains
	u32 lb = GV_LIST_BASE(s_set);
	static g_words lst;
	lst.n = 0;
	w_need(&lst, GV_TT_SIZE / 4 + s_nchunk * 16);
	memset(lst.w, 0, GV_TT_SIZE);
	lst.n = GV_TT_SIZE / 4;
	static u16 tl[GV_TILES];
	static u8 tf[GV_TILES];
	u32 nt = 0;
	for (u32 t = 0; t < GV_TILES; t++)
	{
		const g_words* l = &s_list[t];
		if (!l->n)
			continue;
		u32* e = lst.w + nt * 4;
		e[0] = t;
		e[1] = lb + lst.n * 4;
		e[2] = l->n;
		for (u32 i = 0; i < l->n; i += GV_CHUNK_REFS)
		{
			u32* c = lst.w + lst.n;
			lst.n += 16;
			for (u32 k = 0; k < GV_CHUNK_REFS; k++)
				c[k] = i + k < l->n ? l->w[i + k] : 0;
			c[15] = i + GV_CHUNK_REFS < l->n ? lb + lst.n * 4 : 0;
		}
		tl[nt] = (u16)t;
		tf[nt] = 0;
		if (zr)
		{
			s32 x0 = (s32)(t % GV_TILES_X) * 32, y0 = (s32)(t / GV_TILES_X) * 32;
			s32 x1 = x0 + 31, y1 = y0 + 31 < SW_EFB_H - 1 ? y0 + 31 : SW_EFB_H - 1;
			if (x0 >= zr[0] && y0 >= zr[1] && x1 <= zr[2] && y1 <= zr[3])
				tf[nt] = GV_CT_ZDEAD;
		}
		nt++;
	}
	rec(GV_SEGINFO, 0, 6);
	put(s_id);
	put(s_flags);
	put(s_nprim);
	put(s_ndraw);
	put(s_nref);
	put(s_nstate);
	ddr_rec(GV_PRIM_BASE(s_set), s_prim.w, s_prim.n);
	ddr_rec(GV_STATE_BASE(s_set), s_state.w, s_state.n);
	ddr_rec(lb, lst.w, lst.n);
	u32 w[9] = { GV_CMD_HDR(GV_OP_SEGMENT, 0, 8), GV_PRIM_BASE(s_set), s_prim.n * 4, GV_STATE_BASE(s_set), s_state.n * 4, lb,
	             nt | (s_id & 0xFFFF) << 16, 0, 0 };
	if (zr)
	{
		w[7] = (u32)zr[0] | (u32)zr[1] << 10 | 1u << 31;
		w[8] = (u32)zr[2] | (u32)zr[3] << 10;
	}
	cmd(w, 9);
	check_tiles(GV_CK_SEGMENT, tl, tf, nt);
	g_tot[GV_END_SEGMENTS]++;
	g_tot[GV_END_PRIMS] += s_nprim;
	g_tot[GV_END_REFS] += s_nref;
	if (s_flags & (GV_SI_INEXACT | GV_SI_SPLIT))
		g_tot[GV_END_INEXACT]++;
	s_id++;
	s_set ^= 1;
	seg_clear();
}

//state arena , 8 word aligned
static u32 state_put(const u32* w, u32 n)
{
	u32 ofs = s_state.n / 8;
	w_need(&s_state, n);
	memcpy(s_state.w + s_state.n, w, n * 4);
	s_state.n += n;
	return ofs;
}

static u32 group(u32 k, const u32* w, u32 n)
{
	if (s_grp_ok[k] && !memcmp(s_grp[k], w, n * 4))
		return s_grp_ofs[k];
	memcpy(s_grp[k], w, n * 4);
	s_grp_ok[k] = true;
	s_grp_ofs[k] = state_put(w, n);
	s_nstate++;
	return s_grp_ofs[k];
}

static INLINE u32 raw(u32 a, u32 v)
{
	return a == GV_PAD ? 0xFF000000 : a << 24 | (v & 0xFFFFFF);
}

//the state header of st in the open segment's arena
static u32 state_hdr(const gx_snap* st)
{
	if (s_hdr_ok && s_hdr_seq == st->seq)
		return s_hdr_ofs;
	u32 w[GV_TEVC_WORDS], h[8];
	const u32* bp = st->bp;
	for (u32 i = 0; i < GV_PE_WORDS; i++)
		w[i] = raw(gv_pe_regs[i], bp[gv_pe_regs[i] & 0xFF]);
	h[2] = group(0, w, GV_PE_WORDS);
	for (u32 i = 0; i < GV_TEVC_WORDS; i++)
		w[i] = raw(gv_tevc_reg(i), bp[gv_tevc_reg(i) & 0xFF]);
	h[3] = group(1, w, GV_TEVC_WORDS);
	for (u32 i = 0; i < GV_TEVK_WORDS; i++)
		w[i] = raw(gv_tevk_reg(i), i < 16 ? st->tevreg[i >> 3][i & 7] : bp[gv_tevk_reg(i) & 0xFF]);
	h[4] = group(2, w, GV_TEVK_WORDS);
	for (u32 i = 0; i < GV_TEX_WORDS; i++)
		w[i] = raw(gv_tex_reg(i), bp[gv_tex_reg(i) & 0xFF]);
	h[5] = group(3, w, GV_TEX_WORDS);
	h[0] = gv_isp_word(bp);
	h[1] = gv_wmask(bp[BP_PE_CTRL], bp[BP_BLEND]);
	h[6] = h[7] = 0;
	//a new header only when it differs from the last one
	u32 lh = s_hdr_ok ? s_hdr_ofs * 8 : 0;
	if (!s_hdr_ok || memcmp(s_state.w + lh, h, sizeof(h)))
	{
		s_hdr_ofs = state_put(h, 8);
		s_nstate++;
	}
	s_hdr_ok = true;
	s_hdr_seq = st->seq;
	return s_hdr_ofs;
}

static INLINE u32 prim_words(const gx_prim* p)
{
	return 21 + 12 * ((p->flags >> GX_PF_NCOL_SH) & 3) + 18 * (p->flags & GX_PF_NTEX);
}

static INLINE u32 prim_tiles(const gx_prim* p)
{
	return (u32)(p->x1 / GX_TILE - p->x0 / GX_TILE + 1) * (u32)(p->y1 / GX_TILE - p->y0 / GX_TILE + 1);
}

//room for w more prim words , r more references (each may start a chunk) , a state
static bool fits(u32 w, u32 r)
{
	return s_prim.n + w <= GV_PRIM_SIZE / 4 && s_nchunk + r <= (GV_LIST_SIZE - GV_TT_SIZE) / 64 && s_state.n + 8 + GV_PE_WORDS + GV_TEVC_WORDS + GV_TEVK_WORDS + GV_TEX_WORDS <= GV_STATE_SIZE / 4;
}

static void prim_put(const gx_prim* p, u32 hdr)
{
	u32 o = s_prim.n;
	u32 ncol = (p->flags >> GX_PF_NCOL_SH) & 3, ntex = p->flags & GX_PF_NTEX;
	w_need(&s_prim, prim_words(p));
	u32* w = s_prim.w + o;
	w[0] = (u32)p->x0 | (u32)p->y0 << 16;
	w[1] = (u32)p->x1 | (u32)p->y1 << 16;
	for (u32 k = 0; k < 3; k++)
	{
		w[2 + k] = (u32)p->e[k];
		w[5 + k] = (u32)p->dx[k];
		w[8 + k] = (u32)p->dy[k];
	}
	w[11] = (p->flags & 0xFFFFFF) | (p->bias & 7) << 24;
	w[12] = p->tk[0];
	w[13] = hdr;
	w[14] = p->tk[1];
	//the planes , all u32 words , in struct order
	memcpy(w + 15, &p->z, 6 * 4);
	u32 i = 21;
	memcpy(w + i, p->c, ncol * 12 * 4);
	i += ncol * 12;
	memcpy(w + i, p->t, ntex * 18 * 4);
	i += ntex * 18;
	s_prim.n += i;
	for (s32 ty = p->y0 / GX_TILE; ty <= p->y1 / GX_TILE; ty++)
		for (s32 tx = p->x0 / GX_TILE; tx <= p->x1 / GX_TILE; tx++)
		{
			g_words* l = &s_list[ty * GX_TILES_X + tx];
			if (l->n % GV_CHUNK_REFS == 0)
				s_nchunk++;
			w_put(l, o);
			s_nref++;
		}
	s_nprim++;
}

//the maps the tev samples : preloaded / ci (tmem) , ram
static u32 tex_use()
{
	tev_fetch pl[TEV_FETCH_MAX];
	u32 n = tev_fetch_plan(sw_tev, pl), f = 0;
	for (u32 i = 0; i < n; i++)
	{
		tex_map_src s;
		if (!tex_map_get(sw_tex, pl[i].map, &s))
			continue;
		f |= s.tmem || tex_fmt_ci(s.fmt) ? GV_SI_TMEMTEX : 0;
		f |= s.tmem ? 0 : GV_SI_RAMTEX;
	}
	return f;
}

//rgb565_z16 (format 2) : sw renders 3 samples a pixel in the wii's layout , the fpga model doesn't (docs/fpga/MODEL.md) ,
//its tiles won't match the model
static bool g_f2_warn;

void sw_gold_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	if (!g_rec)
		return;
	if (sw_fmt(st) == SW_PF_RGB565 && !g_f2_warn)
	{
		printf("gx golden : an rgb565_z16 draw (format 2) , the fpga model doesn't model it , expect mismatches\n");
		g_f2_warn = true;
	}
	gx_rs rs;
	gx_rs_setup(&rs, st);
	if (gx_rs_empty(&rs))
		return;
	if (n > g_ntmp)
	{
		gx_prim* m = (gx_prim*)realloc(g_tmp, n * sizeof(gx_prim));
		if (!m)
			return;
		g_tmp = m;
		g_ntmp = n;
	}
	u32 m = 0, w = 0, r = 0;
	for (u32 i = 0; i < n; i++)
		if (gx_prim_setup(&rs, &t[i], &g_tmp[m]))
		{
			w += prim_words(&g_tmp[m]);
			r += prim_tiles(&g_tmp[m]);
			m++;
		}
	if (!m)
		return;
	//the whole draw in one segment if it fits one
	if (!fits(w, r))
		seg_close(0);
	u32 tu = tex_use();
	bool split = false;
	for (u32 i = 0; i < m; i++)
	{
		if (!fits(prim_words(&g_tmp[i]), prim_tiles(&g_tmp[i])))
		{
			s_flags |= GV_SI_SPLIT;
			seg_close(0);
			split = true;
		}
		u32 h = state_hdr(st);
		prim_put(&g_tmp[i], h);
		s_flags |= tu;
	}
	(void)split;
	s_ndraw++;
}

//copy destination [lo , hi) (sw_copy's rows) , false : writes nothing
static bool copy_range(const gx_snap* st, u32* lo, u32* hi)
{
	const u32* bp = st->bp;
	u32 ctrl = bp[BP_COPY];
	u32 w = (bp[BP_COPY_SIZE] & 0x3FF) + 1, h = ((bp[BP_COPY_SIZE] >> 10) & 0x3FF) + 1;
	u32 dst = (bp[BP_COPY_DST] << 5) & GX_PA_MASK;
	u32 stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u64 end;
	if ((ctrl >> 14) & 1)
	{
		u32 s = (ctrl >> 10) & 1 ? bp[BP_COPY_YSCALE] & 0x1FF : 256;
		if (!s)
			s = 256;
		u32 oh = (h - 1) * 256 / s + 1, fm = (ctrl >> 12) & 3;
		//field mode : 1 none , 2 / 3 every other line
		oh = fm == 1 ? 0 : fm ? (oh + 3 - fm) >> 1
		                      : oh;
		if (!oh)
			return false;
		end = dst + (u64)(oh - 1) * stride + ((w + 15) & ~15u) * 2;
	}
	else
	{
		u32 tf = ((ctrl >> 4) & 7) | ((ctrl >> 3) & 1) << 3;
		u32 bw, bh, bsz = 32;
		if (tf == 0)
			bw = 8, bh = 8;
		else if (tf <= 2 || (tf >= 7 && tf <= 10))
			bw = 8, bh = 4;
		else if (tf <= 12)
		{
			bw = 4, bh = 4;
			if (tf == 6)
				bsz = 64;
		}
		else
			return false;
		bool half = (ctrl >> 9) & 1;
		u32 ow = half ? (w + 1) >> 1 : w, oh = half ? (h + 1) >> 1 : h;
		u32 nbx = (ow + bw - 1) / bw, nby = (oh + bh - 1) / bh;
		end = dst + (u64)(nby - 1) * stride + nbx * bsz;
	}
	*lo = dst;
	*hi = end > RAM_SIZE ? RAM_SIZE : (u32)end;
	return *lo < *hi;
}


static void check_tmem(u32 a, u32 n)
{
	static u8 b[TEX_TMEM_SIZE];
	if (n > TEX_TMEM_SIZE)
		n = TEX_TMEM_SIZE;
	for (u32 i = 0; i < n; i++)
	{
		u32 o = (a + i) & TEX_TMEM_MASK;
		b[i] = (u8)(tex_tmem[o >> 2] >> (24 - (o & 3) * 8));
	}
	rec(GV_CHECK_TMEM, 0, 2 + (n + 3) / 4);
	put(a & TEX_TMEM_MASK);
	put(n);
	put_bytes(b, n);
}

//recording starts : the efb , tmem , and the ram textures the sw cache holds
static void start()
{
	rec(GV_INIT, 0, GV_TILES * 2048 + TEX_TMEM_SIZE / 4 + GV_RING_BYTES / 4);
	for (u32 t = 0; t < GV_TILES; t++)
		put_tile(t);
	for (u32 i = 0; i < TEX_TMEM_SIZE / 4; i++)
	{
		u32 v = tex_tmem[i];
		put(v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24);
	}
	u8 ring[GV_RING_BYTES];
	sw_copy_ring(ring, 0);
	put_bytes(ring, GV_RING_BYTES);
	for (u32 i = 0; i < g_nlive; i++)
	{
		u32 lo = g_live[i].lo, hi = g_live[i].hi;
		if (!clip(&lo, &hi))
			continue;
		u32 run = 0, rn = 0;
		for (u32 pa = lo; pa <= hi; pa += 32)
		{
			if (pa < hi && !sent(pa >> 5))
			{
				g_sent[pa >> 8] |= (u8)(1 << ((pa >> 5) & 7));
				if (!rn)
					run = pa;
				rn += 32;
				continue;
			}
			if (rn)
				mem_rec(run, rn);
			rn = 0;
		}
	}
}

static void finish()
{
	seg_close(0);
	static u16 tl[GV_TILES];
	for (u32 t = 0; t < GV_TILES; t++)
		tl[t] = (u16)t;
	check_tiles(GV_CK_FINAL, tl, 0, GV_TILES);
	rec(GV_END, 0, GV_END_N);
	for (u32 i = 0; i < GV_END_N; i++)
		put(g_tot[i]);
	flush();
	fflush(g_f);
	g_rec = false;
	g_done = true;
}

//recording iff the window holds the current frame
static void window()
{
	if (g_done || !g_f)
		return;
	bool on = g_xfb >= g_skip && (!g_count || g_xfb < g_skip + g_count);
	if (on && !g_rec)
	{
		g_rec = true;
		start();
	}
	else if (!on && g_rec)
		finish();
}

void sw_gold_open(const char* file, u32 skip, u32 count)
{
	g_f = fopen(file, "wb");
	g_shadow = (u8*)calloc(RAM_SIZE, 1);
	g_sent = (u8*)calloc(RAM_SIZE / 256, 1);
	if (!g_f || !g_shadow || !g_sent)
	{
		EMUWARN("gx golden: can't write %s", file);
		if (g_f)
			fclose(g_f);
		g_f = 0;
		return;
	}
	sw_gold = true;
	tex_ram_read_hook = tex_read;
	g_skip = skip;
	g_count = count;
	g_xfb = s_set = s_id = s_fence = g_nlive = g_ndead = 0;
	g_rec = g_done = g_stale = g_unfenced = false;
	memset(g_tot, 0, sizeof(g_tot));
	seg_clear();
	u32 h[8] = { GV_MAGIC, GV_VERSION, RAM_SIZE, SW_EFB_W, SW_EFB_H, GX_TILE, skip, count };
	for (u32 i = 0; i < 8; i++)
		put(h[i]);
	window();
}

void sw_gold_close()
{
	if (!g_f)
		return;
	if (g_rec)
		finish();
	flush();
	fclose(g_f);
	g_f = 0;
	sw_gold = false;
	tex_ram_read_hook = 0;
	free(g_shadow);
	free(g_sent);
	free(g_live);
	free(g_dead);
	free(g_tmp);
	free(s_prim.w);
	free(s_state.w);
	for (u32 t = 0; t < GV_TILES; t++)
		free(s_list[t].w);
	g_shadow = g_sent = 0;
	g_live = g_dead = 0;
	g_nlive = g_clive = g_ndead = g_cdead = 0;
	g_tmp = 0;
	g_ntmp = 0;
	memset(&s_prim, 0, sizeof(s_prim));
	memset(&s_state, 0, sizeof(s_state));
	memset(s_list, 0, sizeof(s_list));
}

void sw_gold_reset()
{
	g_nlive = 0;
	g_stale = false;
	if (!g_rec)
		return;
	seg_clear();
	u32 w = GV_CMD_HDR(GV_OP_EFB_RESET, 0, 0);
	cmd(&w, 1);
}

void sw_gold_op(const gx_snap* st, u32 reg, bool post)
{
	const u32* bp = st->bp;
	if (reg == BP_COPY)
	{
		u32 ctrl = bp[BP_COPY], lo, hi;
		bool rng = copy_range(st, &lo, &hi);
		if (!post)
		{
			if (!g_rec)
				return;
			//ZDEAD : the copy clears z w/o reading it (copy_clear : from x & ~1 , a multiple of 4 columns , the rows
			//it clears whole , z test always and update)
			s32 zr[4];
			bool zd = (ctrl >> 11) & 1 && (bp[BP_ZMODE] & 0x1F) == 0x1F && sw_fmt(st) != SW_PF_Z24;
			s32 x0 = (s32)(bp[BP_COPY_SRC] & 0x3FE), y0 = (s32)((bp[BP_COPY_SRC] >> 10) & 0x3FF);
			u32 fr = sw_clear_full(((bp[BP_COPY_SIZE] >> 10) & 0x3FF) + 1, (ctrl >> 1) & 1, y0 & 1);
			s32 x1 = x0 + (s32)((bp[BP_COPY_SIZE] & 0x3FF) | 3), y1 = y0 + (s32)fr - 1;
			zd = zd && fr;
			zr[0] = x0 < SW_EFB_W - 1 ? x0 : SW_EFB_W - 1;
			zr[1] = y0 < SW_EFB_H - 1 ? y0 : SW_EFB_H - 1;
			zr[2] = x1 < SW_EFB_W - 1 ? x1 : SW_EFB_W - 1;
			zr[3] = y1 < SW_EFB_H - 1 ? y1 : SW_EFB_H - 1;
			seg_close(zd ? zr : 0);
			if (rng)
				mem_sync(lo, hi);
			static const u8 r[14] = { BP_COPY_SRC, BP_COPY_SIZE, BP_COPY_DST, BP_COPY_STRIDE, BP_COPY_YSCALE, BP_CLEAR_AR,
			                          BP_CLEAR_GB, BP_CLEAR_Z, BP_COPY_FILTER0, BP_COPY_FILTER1, BP_PE_CTRL, BP_BLEND, BP_ZMODE, BP_COPY };
			u32 w[15];
			w[0] = GV_CMD_HDR(GV_OP_COPY, 0, 14);
			for (u32 i = 0; i < 14; i++)
				w[i + 1] = raw(r[i], bp[r[i]]);
			cmd(w, 15);
			g_tot[GV_END_COPIES]++;
			return;
		}
		if (rng)
		{
			//sw dropped the cached images the copy overwrote
			for (u32 i = 0; i < g_nlive;)
				if (g_live[i].lo < hi && lo < g_live[i].hi)
					g_live[i] = g_live[--g_nlive];
				else
					i++;
		}
		if (g_rec)
		{
			if (rng)
			{
				u32 n = hi - lo;
				rec(GV_CHECK_RAM, 0, 2 + (n + 3) / 4);
				put(lo);
				put(n);
				for (u32 i = 0; i < n; i += 4)
				{
					u32 v = 0;
					for (u32 k = 0; k < 4 && i + k < n; k++)
						v |= (u32)g_r8(lo + i + k) << (k * 8);
					put(v);
				}
				//the model has these lines now (its own copy + the bytes sent before)
				u32 a = lo, e = hi;
				clip(&a, &e);
				for (u32 pa = a; pa < e; pa += 32)
				{
					ram_line(pa, g_shadow + pa);
					g_sent[pa >> 8] |= (u8)(1 << ((pa >> 5) & 7));
				}
			}
			if ((ctrl >> 11) & 1)
			{
				//the tiles the clear touched
				s32 x0 = (s32)(bp[BP_COPY_SRC] & 0x3FF), y0 = (s32)((bp[BP_COPY_SRC] >> 10) & 0x3FF);
				s32 x1 = x0 + (s32)((bp[BP_COPY_SIZE] & 0x3FF) | 3), y1 = y0 + (s32)((bp[BP_COPY_SIZE] >> 10) & 0x3FF);
				x0 = x0 < SW_EFB_W - 1 ? x0 : SW_EFB_W - 1;
				y0 = y0 < SW_EFB_H - 1 ? y0 : SW_EFB_H - 1;
				x1 = x1 < SW_EFB_W - 1 ? x1 : SW_EFB_W - 1;
				y1 = y1 < SW_EFB_H - 1 ? y1 : SW_EFB_H - 1;
				static u16 tl[GV_TILES];
				u32 nt = 0;
				for (s32 ty = y0 / 32; ty <= y1 / 32; ty++)
					for (s32 tx = x0 / 32; tx <= x1 / 32; tx++)
						tl[nt++] = (u16)(ty * GV_TILES_X + tx);
				check_tiles(GV_CK_CLEAR, tl, 0, nt);
			}
		}
		if ((ctrl >> 14) & 1)
		{
			if (g_rec)
				cmd1(GV_OP_MARK, GV_MARK_EOF, g_xfb);
			g_tot[GV_END_FRAMES] += g_rec;
			g_xfb++;
			window();
		}
		return;
	}
	if (reg == BP_TEX_INVAL)
	{
		if (post)
			return;
		//the sw cache drops every ram image , the open segment may still have used them
		if (g_rec && s_nprim)
			for (u32 i = 0; i < g_nlive; i++)
				range_add(&g_dead, &g_ndead, &g_cdead, g_live[i].lo, g_live[i].hi);
		g_nlive = 0;
		g_stale = false;
		if (g_rec)
		{
			u32 w[2] = { GV_CMD_HDR(GV_OP_TEX_INVAL, 0, 1), raw(BP_TEX_INVAL, bp[BP_TEX_INVAL]) };
			cmd(w, 2);
		}
		return;
	}
	if ((reg != BP_PRELOAD && reg != BP_TLUT_LOAD) || !g_rec)
		return;
	bool pre = reg == BP_PRELOAD;
	u32 pa = ((bp[pre ? BP_PRELOAD_ADDR : BP_TLUT_ADDR] & 0xFFFFFF) << 5) & GX_PA_MASK;
	u32 v = bp[reg];
	if (!post)
	{
		//conservative conflict rule (COMMANDS.md 7.4) : the open segment sampled a preloaded or ci map
		if (s_flags & GV_SI_TMEMTEX)
			seg_close(0);
		u32 n = pre ? ((((v >> 15) & 3) == 3 ? 64 : 32) * (v & 0x7FFF)) : 32 * ((v >> 10) & 0x7FF);
		if (pa < RAM_SIZE)
			mem_sync(pa, pa + n > RAM_SIZE ? RAM_SIZE : pa + n);
		if (pre)
		{
			u32 w[5] = { GV_CMD_HDR(GV_OP_PRELOAD, 0, 4), raw(BP_PRELOAD_ADDR, bp[BP_PRELOAD_ADDR]),
			             raw(BP_PRELOAD_EVEN, bp[BP_PRELOAD_EVEN]), raw(BP_PRELOAD_ODD, bp[BP_PRELOAD_ODD]), raw(BP_PRELOAD, v) };
			cmd(w, 5);
		}
		else
		{
			u32 w[3] = { GV_CMD_HDR(GV_OP_TLUT_LOAD, 0, 2), raw(BP_TLUT_ADDR, bp[BP_TLUT_ADDR]), raw(BP_TLUT_LOAD, v) };
			cmd(w, 3);
		}
		return;
	}
	if (pre)
	{
		u32 n = (v & 0x7FFF) * 32;
		check_tmem((bp[BP_PRELOAD_EVEN] & 0x7FFF) << 5, n);
		if (((v >> 15) & 3) == 3)
			check_tmem((bp[BP_PRELOAD_ODD] & 0x7FFF) << 5, n);
	}
	else
	{
		//the tlut lines written (tex_tlut_load) , wrapping in the odd half
		u32 n = (v >> 10) & 0x7FF, l0 = (v & 0x3FF) << 4;
		n = n ? (((n - 1) & 0x3FF) + 1) * 16 : 0;
		u32 n0 = n < TEX_TLUT_LINES - l0 ? n : TEX_TLUT_LINES - l0;
		if (n0)
			check_tmem(TEX_TLUT_BASE + l0 * 32, n0 * 32);
		if (n > n0)
			check_tmem(TEX_TLUT_BASE, (n - n0) * 32);
	}
}

void sw_gold_sync()
{
	if (!g_rec)
		return;
	seg_close(0);
	cmd1(GV_OP_FENCE, 0, ++s_fence);
	g_tot[GV_END_FENCES]++;
}

void sw_gold_efb(u32 x, u32 y, bool z, bool w, u32 raw_v, u32 v)
{
	if (!g_rec)
		return;
	seg_close(0);
	if (g_unfenced)
		sw_gold_sync();
	rec(w ? GV_POKE : GV_PEEK, 0, 5);
	put(x);
	put(y);
	put(z);
	put(raw_v);
	put(v);
}
