//the tile engine model : windows of draws between barriers , tiles in order , per tile a frame buffer load ,
//the isp (clocks per prim) , the tsp front feeding the texture queue , the texture cache and its memory , the
//store and copies . docs/fpga/TEXTURE_STUDY.md describes the model and its limits
#include "gxs_sim.h"
#include <algorithm>
#include <math.h>
#include <string.h>
#include <unordered_set>

//---- cache
void gxs_cache::init(int bytes, int line, int w)
{
	ways = w < 1 ? 1 : w;
	sets = bytes / line / ways;
	if (sets < 1)
		sets = 1;
	tag.assign((size_t)sets * ways, 0);
	age.assign((size_t)sets * ways, 0);
	clk = 0;
}

void gxs_cache::flush()
{
	std::fill(tag.begin(), tag.end(), 0);
}

bool gxs_cache::has(uint32_t line) const
{
	const uint32_t* t = &tag[(size_t)(line % sets) * ways];
	for (int i = 0; i < ways; i++)
		if (t[i] == line + 1)
			return true;
	return false;
}

void gxs_cache::touch(uint32_t line)
{
	size_t b = (size_t)(line % sets) * ways;
	for (int i = 0; i < ways; i++)
		if (tag[b + i] == line + 1)
			age[b + i] = ++clk;
}

void gxs_cache::fill(uint32_t line)
{
	size_t b = (size_t)(line % sets) * ways;
	int v = 0;
	for (int i = 0; i < ways; i++)
	{
		if (tag[b + i] == line + 1)
		{
			age[b + i] = ++clk;
			return;
		}
		if (tag[b + i] == 0 || (tag[b + v] != 0 && age[b + i] < age[b + v]))
			v = i;
	}
	tag[b + v] = line + 1;
	age[b + v] = ++clk;
}

void gxs_cache::inval_range(uint32_t l0, uint32_t l1)
{
	for (size_t i = 0; i < tag.size(); i++)
		if (tag[i] && tag[i] - 1 >= l0 && tag[i] - 1 < l1)
			tag[i] = 0;
}

//---- streams
uint32_t gxs_lines(const gxs_grp& g, int lsh, uint32_t* out)
{
	uint32_t n = 0;
	uint32_t base = (g.flags & GXT_F_TMEM) ? 0x4000000 : 0;//tmem : its own space
	for (uint32_t i = 0; i < g.n; i++)
	{
		uint32_t a = base + g.taps[i];
		for (int h = 0; h < (g.fmt == 6 ? 2 : 1); h++)
		{
			//rgba8 : the g b half , 32 bytes on in ram , the odd bank in tmem
			uint32_t l = (a + (h ? (base ? 0x80000 : 32) : 0)) >> lsh;
			uint32_t j = 0;
			while (j < n && out[j] != l)
				j++;
			if (j == n && n < 16)
				out[n++] = l;
		}
	}
	return n;
}

static uint32_t pop4(uint32_t m)
{
	return (m & 1) + (m >> 1 & 1) + (m >> 2 & 1) + (m >> 3 & 1);
}

//pixel b of a quad , vis : the quad's pixels that get here : its texture groups . the first one also gets the indirect
//groups of the pixels that don't (their texels are fetched for the lod)
static void emit(const gxs_cfg& c, const gxs_frame& fr, uint32_t qi, uint32_t b, uint32_t vis, uint32_t ntev, uint32_t tile,
                 double avail, std::vector<gxs_px>& px, std::vector<gxs_grp>& g, std::vector<uint32_t>& syn)
{
	const gxs_quad& q = fr.quads[qi];
	gxs_px p;
	p.avail = avail;
	p.g0 = (uint32_t)g.size();
	bool tex = false;
	for (uint32_t f = q.f0; f < q.f0 + q.nf; f++)
		tex |= (fr.fetches[f].mask >> b & 1) && !(fr.fetches[f].flags & GXT_F_NONE);
	if (c.synth_ind && tex)
	{
		//a 128x128 i8 bump map at 23 MB , one texel per 2x2 screen pixels , bilinear
		uint32_t sx = (tile % 20 * 32 + q.x + (b & 1)) >> 1, sy = (tile / 20 * 32 + q.y + (b >> 1)) >> 1;
		gxs_grp s = { 0, (uint32_t)syn.size(), 4, 1, GXT_F_LIN | GXT_F_IND };
		for (uint32_t i = 0; i < 4; i++)
		{
			uint32_t tx = (sx + (i & 1)) & 127, ty = (sy + (i >> 1)) & 127;
			syn.push_back(0x1700000 + ((ty >> 2) * 16 + (tx >> 3)) * 32 + (ty & 3) * 8 + (tx & 7));
		}
		g.push_back(s);
	}
	for (uint32_t f = q.f0; f < q.f0 + q.nf; f++)
	{
		const gxs_fetch& fe = fr.fetches[f];
		if (fe.flags & GXT_F_NONE)
			continue;
		uint32_t pm = 1u << b;
		if ((fe.flags & GXT_F_IND) && !(vis & (pm - 1)))
			pm |= ~vis & 15;
		//its own group last , the dependent ones wait for it
		for (uint32_t i = 1; i <= 4; i++)
		{
			uint32_t p4 = (b + i) & 3;
			if (!(fe.mask & pm & 1u << p4))
				continue;
			uint32_t k = pop4(fe.mask & ((1u << p4) - 1));
			gxs_grp x = { &fr.taps[fe.tap0 + k * fe.per], 0, fe.per, fe.fmt, fe.flags | (c.synth_ind ? GXT_F_DEP : 0) };
			g.push_back(x);
		}
	}
	p.ng = (uint32_t)g.size() - p.g0;
	uint32_t cg = (p.ng + c.tsp_rate - 1) / c.tsp_rate, ct = (ntev + c.tev_clk - 1) / c.tev_clk;
	p.cost = std::max(1u, std::max(cg, ct));
	px.push_back(p);
}

void gxs_tile_stream(const gxs_cfg& c, const gxs_frame& fr, const std::vector<uint32_t>& draws, uint32_t tile,
                     std::vector<gxs_px>& px, std::vector<gxs_grp>& g, std::vector<uint32_t>& syn, double isp0, double* isp_end)
{
	px.clear();
	g.clear();
	syn.clear();
	double isp = isp0;
	static int32_t wq[1024];
	static uint16_t wd[1024];
	static uint8_t wb[1024];
	static bool winit;
	if (!winit)
	{
		memset(wq, -1, sizeof(wq));
		winit = true;
	}
	std::vector<uint32_t> chunk;//prims of the current hsr batch , w/ their draw in wdraw
	std::vector<uint32_t> cdraw;
	auto flush = [&]() {
		if (chunk.empty())
			return;
		for (size_t k = 0; k < chunk.size(); k++)
		{
			const gxs_prim& p = fr.prims[chunk[k]];
			isp += c.isp_setup + p.rows;
			for (uint32_t qi = p.q0; qi < p.q0 + p.nq; qi++)
			{
				const gxs_quad& q = fr.quads[qi];
				for (uint32_t b = 0; b < 4; b++)
				{
					if (!(q.written >> b & 1))
						continue;
					uint32_t pos = (q.y + (b >> 1)) * 32 + q.x + (b & 1);
					wq[pos] = (int32_t)qi;
					wb[pos] = (uint8_t)b;
					wd[pos] = (uint16_t)k;
				}
			}
		}
		//the visible pixels , raster order
		for (uint32_t pos = 0; pos < 1024; pos++)
		{
			if (wq[pos] < 0)
				continue;
			uint32_t q0 = pos & ~33u, vis = 0;
			for (uint32_t b = 0; b < 4; b++)
				vis |= (uint32_t)(wq[q0 + (b >> 1) * 32 + (b & 1)] == wq[pos]) << b;
			emit(c, fr, (uint32_t)wq[pos], wb[pos], vis, fr.draws[cdraw[wd[pos]]].ntev, tile, isp, px, g, syn);
		}
		memset(wq, -1, sizeof(wq));
		chunk.clear();
		cdraw.clear();
	};
	for (uint32_t di : draws)
	{
		const gxs_draw& d = fr.draws[di];
		int x = d.tlx[tile];
		if (x < 0)
			continue;
		const gxs_tl& tl = d.tl[x];
		if (c.hsr && d.ovw)
		{
			for (uint32_t pi : tl.prims)
			{
				chunk.push_back(pi);
				cdraw.push_back(di);
				if ((int)chunk.size() >= c.batch)
					flush();
			}
			continue;
		}
		flush();
		for (uint32_t pi : tl.prims)
		{
			const gxs_prim& p = fr.prims[pi];
			isp += c.isp_setup + p.rows;
			for (uint32_t qi = p.q0; qi < p.q0 + p.nq; qi++)
			{
				const gxs_quad& q = fr.quads[qi];
				for (uint32_t b = 0; b < 4; b++)
					if (q.shaded >> b & 1)
						emit(c, fr, qi, b, q.shaded, d.ntev, tile, isp, px, g, syn);
			}
		}
	}
	flush();
	for (gxs_grp& x : g)
		if (!x.taps)
			x.taps = &syn[x.so];
	*isp_end = isp;
}

static uint32_t morton(uint32_t x, uint32_t y)
{
	uint32_t r = 0;
	for (int i = 0; i < 8; i++)
		r |= (x >> i & 1) << (2 * i) | (y >> i & 1) << (2 * i + 1);
	return r;
}

void gxs_tile_order(int order, const bool* touched, std::vector<uint32_t>& out)
{
	out.clear();
	for (uint32_t ty = 0; ty < 17; ty++)
		for (uint32_t i = 0; i < 20; i++)
		{
			uint32_t tx = order == 1 && (ty & 1) ? 19 - i : i;
			if (touched[ty * 20 + tx])
				out.push_back(ty * 20 + tx);
		}
	if (order == 2)
		std::sort(out.begin(), out.end(), [](uint32_t a, uint32_t b) { return morton(a % 20, a / 20) < morton(b % 20, b / 20); });
}

//---- the model
void gxs_sim::init(const gxs_cfg& cfg)
{
	c = cfg;
	m[0].init_ddr3(c.clk, c.dd_lat, c.dd_spread, c.dd_tail_p, c.dd_tail, c.dd_out, c.dd_busy);
	m[1].init_sdram(c.clk, c.sd_clk, c.sd_ovh);
	lsh = 0;
	while ((1 << lsh) < c.c_line)
		lsh++;
	tc.init(c.c_kb * 1024, 1 << lsh, c.c_ways);
	memset(&s, 0, sizeof(s));
	memset(tstate, 0, sizeof(tstate));
	memset(st_pend, 0, sizeof(st_pend));
	memset(slot, 0, sizeof(slot));
	memset(slot_use, 0, sizeof(slot_use));
	slot_clk = 0;
	inval_pend = true;
	t = 0;
}

//efb copy destination bytes for n source pixels
double gxs_copy_bpp(const gxt_copy& cp)
{
	if (cp.xfb)
		return 2;
	uint32_t tf = ((cp.ctrl >> 4) & 7) | ((cp.ctrl >> 3) & 1) << 3;
	double b = 1;//8 bit formats
	if (tf == 0)
		b = 0.5;
	else if (tf == 6)
		b = 4;
	else if ((tf >= 3 && tf <= 5) || tf >= 11)
		b = 2;
	return (cp.ctrl >> 9 & 1) ? b / 4 : b;
}

uint32_t gxs_copy_px(const gxt_copy& cp, uint32_t tile, uint32_t* clr, bool* whole)
{
	int tx = (int)(tile % 20 * 32), ty = (int)(tile / 20 * 32), ty1 = std::min(ty + 32, 528);
	int x0 = std::max(tx, (int)cp.x), x1 = std::min(tx + 32, (int)(cp.x + cp.w));
	int cx1 = std::min(tx + 32, (int)(cp.x + ((cp.w - 1) | 3) + 1));
	int y0 = std::max(ty, (int)cp.y), y1 = std::min(ty1, (int)(cp.y + cp.h));
	int h = std::max(y1 - y0, 0);
	*clr = cp.clear ? (uint32_t)(std::max(cx1 - x0, 0) * h) : 0;
	*whole = *clr && x0 == tx && cx1 == tx + 32 && h == ty1 - ty;
	return (uint32_t)(std::max(x1 - x0, 0) * h);
}

namespace
{
struct tjob
{
	uint32_t tile;
	std::vector<gxs_px> px;
	std::vector<gxs_grp> g;
	std::vector<uint32_t> syn;
	uint32_t ld_c, ld_z, st_c, st_z, cp_w;
	uint32_t cmd_b;//command stream bytes (ddr3) : tile list chunks , prim records , states
	int nstate;
	uint64_t nent, served;
	int ld_rem, st_rem;
	bool ended;
};
struct qent
{
	uint32_t nl, got;
	uint32_t line[16];
	double known;
	int64_t dep_on;
	uint32_t job;
	bool served, ind;
};
}// namespace

struct gxs_run
{
	gxs_sim* S;
	const gxs_frame* fr;
	void fb_xfer(gxs_mem* mm, int mi, uint32_t base, uint32_t bytes, bool wr, uint32_t tag, double t, int* rem)
	{
		for (uint32_t o = 0; o < bytes; o += 256)
		{
			mm->enq(1, base + o, std::min(256u, bytes - o), wr, tag, t);
			(*rem)++;
		}
		(void)mi;
	}
	void window(const std::vector<uint32_t>& wd, const gxt_copy* cp);
	void copy_after(const gxt_copy* cp, const bool* fused);
};

static const double INF = 1e300;

//waits until both memories are idle
static double drain(gxs_sim* S, double t)
{
	for (;;)
	{
		bool any = false;
		double n = INF;
		for (int i = 0; i < 2; i++)
		{
			S->m[i].advance(t);
			uint32_t tag;
			while (S->m[i].done(t, &tag))
				;
			if (!S->m[i].idle())
			{
				any = true;
				n = std::min(n, S->m[i].next_event());
			}
		}
		if (!any)
			return t;
		t = std::max(t + 1, ceil(n));
	}
}

void gxs_run::copy_after(const gxt_copy* cp, const bool* fused)
{
	gxs_cfg& c = S->c;
	if (c.fb_ideal)
		return;
	gxs_mem* fb = &S->m[c.fb_mem];
	double bpp = gxs_copy_bpp(*cp);
	double t0 = S->t;
	uint32_t dst_b = 0;
	for (uint32_t tile = 0; tile < 340; tile++)
	{
		if (fused && fused[tile])
			continue;
		bool whole;
		uint32_t cn, n = gxs_copy_px(*cp, tile, &cn, &whole);
		if (n && S->tstate[tile] == 0)
		{
			uint32_t b = n * c.fb_bpp;
			int r = 0;
			fb_xfer(fb, c.fb_mem, 0x1800000 + tile * 4096, b, false, 0x80000003, S->t, &r);
			S->s.fb_copy_rd += b;
			(c.fb_mem ? S->s.sd_fb_rd : S->s.dd_fb_rd) += b;
			S->s.fb_st_c_used += S->st_pend[tile][0];
			S->st_pend[tile][0] = 0;
		}
		if (n)
		{
			uint32_t w = (uint32_t)(n * bpp);
			S->m[0].enq(1, cp->dst + dst_b, w, true, 0x80000003, S->t);
			dst_b += w;
			S->s.dd_copy_wr += w;
		}
		if (cn)
		{
			if (whole && c.fb_skip_clear)
			{
				S->tstate[tile] = 1;
				S->st_pend[tile][0] = S->st_pend[tile][1] = 0;
			}
			else
			{
				int r = 0;
				uint32_t b = cn * c.fb_bpp;
				fb_xfer(fb, c.fb_mem, 0x1800000 + tile * 4096, b, true, 0x80000003, S->t, &r);
				fb_xfer(fb, c.fb_mem, 0x1C00000 + tile * 4096, b, true, 0x80000003, S->t, &r);
				(c.fb_mem ? S->s.sd_fb_wr : S->s.dd_fb_wr) += 2 * b;
				S->s.fb_st_c += b;
				S->s.fb_st_z += b;
				S->tstate[tile] = 0;
			}
		}
	}
	//a copy to a texture : the cache lines it overwrote
	uint32_t all = (uint32_t)(cp->w * cp->h * bpp);
	if (!cp->xfb && all)
		S->tc.inval_range(cp->dst >> S->lsh, (cp->dst + all + (1u << S->lsh) - 1) >> S->lsh);
	S->t = drain(S, S->t);
	S->s.c_copy += S->t - t0;
}

void gxs_run::window(const std::vector<uint32_t>& wd, const gxt_copy* cp)
{
	gxs_sim& M = *S;
	gxs_cfg& c = M.c;
	gxs_stat& st = M.s;
	const gxs_frame& F = *fr;
	st.windows++;
	if (M.inval_pend)
	{
		M.tc.flush();
		M.inval_pend = false;
		st.flushes++;
	}
	//tiles , their frame buffer work
	bool touched[340] = {};
	for (uint32_t di : wd)
		for (const gxs_tl& tl : F.draws[di].tl)
			touched[tl.tile] = true;
	std::vector<uint32_t> order;
	gxs_tile_order(c.order, touched, order);
	std::vector<tjob> J(order.size());
	bool fused[340] = {};
	bool fuse = c.fb_fuse && cp;
	double bpp = cp ? gxs_copy_bpp(*cp) : 0;
	for (size_t k = 0; k < J.size(); k++)
	{
		tjob& j = J[k];
		uint32_t tile = order[k];
		j.tile = tile;
		bool zen = false, zw = false, first = true, cov_c = false, cov_z = false;
		uint32_t wr = 0, nref = 0, pb = 0, sb = 0;
		uint32_t chunks[32] = {};
		static uint8_t pix[1024];
		memset(pix, 0, sizeof(pix));
		for (uint32_t di : wd)
		{
			const gxs_draw& d = F.draws[di];
			if (d.tlx[tile] < 0)
				continue;
			zen |= (d.flags & GXT_S_ZEN) != 0;
			uint32_t nw = 0;
			//the draw's state : a state store slot (lru) , a miss reads the whole record (header + 4 groups)
			if (c.cmd)
			{
				int hit = -1, v = 0;
				int ns = std::max(1, std::min(c.st_slots, 16));
				for (int i = 0; i < ns; i++)
				{
					if (M.slot[i] == d.state)
						hit = i;
					if (M.slot_use[i] < M.slot_use[v])
						v = i;
				}
				if (hit < 0)
				{
					hit = v;
					M.slot[v] = d.state;
					sb += 32 + (24 + 80 + 24 + 64) * 4;
				}
				M.slot_use[hit] = ++M.slot_clk;
			}
			for (uint32_t pi : d.tl[d.tlx[tile]].prims)
			{
				const gxs_prim& p = F.prims[pi];
				//the geometry words of every ref , the attributes only for prims w/ pixels (the model's rule)
				nref++;
				pb += 21 * 4 + (p.nq ? d.prim_b - 21 * 4 : 0);
				for (uint32_t qi = p.q0; qi < p.q0 + p.nq; qi++)
				{
					const gxs_quad& q = F.quads[qi];
					for (uint32_t b = 0; b < 4; b++)
					{
						if (!(q.written >> b & 1))
							continue;
						uint32_t y = q.y + (b >> 1), x = q.x + (b & 1);
						chunks[y] |= 1u << (x >> 3);
						if (!pix[y * 32 + x])
							nw++;
						pix[y * 32 + x] = 1;
					}
				}
			}
			wr += nw;
			bool zupd = (d.flags & GXT_S_ZEN) && (d.flags & GXT_S_ZUPD) && nw;
			zw |= zupd;
			if (first)
			{
				//the first draw overwrites the whole tile w/o reading it
				bool full = nw == 1024;
				cov_c = full && (d.flags & GXT_S_CUPD) && !(d.flags & (GXT_S_BLEND | GXT_S_LOGIC));
				cov_z = full && zupd && d.zfunc == 7;
				first = false;
			}
		}
		uint32_t tb = 1024 * c.fb_bpp;
		bool clr = M.tstate[tile] == 1 && c.fb_skip_clear;
		j.ld_c = clr || (c.fb_cover && cov_c) ? 0 : tb;
		j.ld_z = !zen || clr || (c.fb_cover && cov_z) ? 0 : tb;
		bool whole = false;
		uint32_t cn = 0, n = cp ? gxs_copy_px(*cp, tile, &cn, &whole) : 0;
		j.cp_w = fuse && n ? (uint32_t)(n * bpp) : 0;
		fused[tile] = fuse && n;
		bool gone = fused[tile] && whole && c.fb_skip_clear;//copied out , then cleared
		uint32_t dirty = 0;
		for (int y = 0; y < 32; y++)
			dirty += pop4(chunks[y] & 15);
		j.st_c = tb;
		if (gone || !wr)
			j.st_c = 0;
		else if (c.fb_dirty && !clr)
			j.st_c = dirty * 8 * c.fb_bpp;
		j.st_z = gone || !zw ? 0 : tb;
		//leaving the cleared state (or a partial clear after a fused copy) : both planes go to memory
		if ((M.tstate[tile] == 1 && (j.st_c || j.st_z)) || (fused[tile] && cn && !gone))
			j.st_c = j.st_z = tb;
		j.nstate = M.tstate[tile];
		if (gone)
			j.nstate = 1;
		else if (j.st_c || j.st_z)
			j.nstate = 0;
		if (c.fb_ideal)
			j.ld_c = j.ld_z = j.st_c = j.st_z = j.cp_w = 0;
		//the tile table entry (16 B) , the list chunks (15 refs in 64 B)
		j.cmd_b = 0;
		if (c.cmd && !c.fb_ideal)
		{
			uint32_t lb = 16 + (nref + 14) / 15 * 64;
			j.cmd_b = lb + pb + sb;
			st.dd_list += lb;
			st.dd_prim += pb;
			st.dd_state += sb;
		}
		j.ld_rem = j.st_rem = 0;
		j.ended = false;
		j.served = 0;
	}
	//---- the engine
	gxs_mem* mt = &M.m[c.tex_mem];
	gxs_mem* mf = &M.m[c.fb_mem];
	int Q = std::max(1, c.q_depth);
	std::vector<qent> ring(Q);
	int64_t head = 0, tail = 0, wp = 0;
	static double ind_t[4096];
	std::vector<std::pair<uint32_t, bool>> pend;
	std::unordered_set<uint32_t> pfl;//prefetched lines not used yet
	int dem_out = 0, pf_out = 0, fb_out = 0;
	size_t n = J.size(), kf = 0, kl = 0, ke = 0, pf = 0;
	uint32_t gi = 0;
	int64_t ind_seq = -1;
	double t = M.t, front_next = t, pix_start = t, isp_free = t;
	auto ready = [&](const qent& e) {
		if (c.q_ideal)
			return true;
		for (uint32_t i = 0; i < e.nl; i++)
			if (!(e.got >> i & 1) && !M.tc.has(e.line[i]))
				return false;
		return true;
	};
	auto pending = [&](uint32_t l) {
		for (auto& p : pend)
			if (p.first == l)
				return true;
		return false;
	};
	auto issue = [&](uint32_t l, bool pfx) {
		mt->enq(0, l << M.lsh, 1u << M.lsh, false, l, t);
		pend.push_back({ l, pfx });
		(pfx ? pf_out : dem_out)++;
		st.miss++;
		(c.tex_mem ? st.sd_tex : st.dd_tex) += 1u << M.lsh;
		if (pfx)
		{
			st.pf++;
			pfl.insert(l);
		}
	};
	for (;;)
	{
		bool prog = false, served_any = false, w_fb = false, w_isp = false, w_full = false;
		//memory
		for (int mi = 0; mi < 2; mi++)
		{
			gxs_mem* mm = &M.m[mi];
			mm->advance(t);
			uint32_t tag;
			while (mm->done(t, &tag))
			{
				prog = true;
				if (tag & 0x80000000)
				{
					uint32_t k = (tag >> 2) & 0xFFFFF, ty = tag & 3;
					if (ty == 0 && k < n)
						J[k].ld_rem--;
					else if (ty == 1 && k < n)
						J[k].st_rem--;
					if (ty <= 2)
						fb_out--;
					continue;
				}
				//a texture line
				for (size_t i = 0; i < pend.size(); i++)
				{
					if (pend[i].first != tag)
						continue;
					(pend[i].second ? pf_out : dem_out)--;
					pend.erase(pend.begin() + (long)i);
					break;
				}
				M.tc.fill(tag);
				//the hold registers of the oldest direct and indirect entries
				bool hd = false, hn = false;
				for (int64_t s = head; s < tail && !(hd && hn); s++)
				{
					qent& e = ring[s % Q];
					if (e.served || (e.ind ? hn : hd))
						continue;
					(e.ind ? hn : hd) = true;
					for (uint32_t i = 0; i < e.nl; i++)
						if (e.line[i] == tag)
							e.got |= 1u << i;
				}
			}
		}
		//tile loads (and the isp , one tile ahead of the front)
		while (kl < n && kl <= kf + 1 && (kl < 2 || (J[kl - 2].ended && J[kl - 2].st_rem == 0)))
		{
			tjob& j = J[kl];
			double isp_end;
			gxs_tile_stream(c, F, wd, j.tile, j.px, j.g, j.syn, std::max(isp_free, t), &isp_end);
			isp_free = isp_end;
			j.nent = 0;
			for (const gxs_px& p : j.px)
				j.nent += std::max(1u, p.ng);
			uint32_t tag = 0x80000000 | (uint32_t)kl << 2;
			//the tile's commands come from ddr3 w/ the frame buffer transfers (low priority) , the tile starts
			//when both are in
			fb_xfer(&M.m[0], 0, 0x1000000, j.cmd_b, false, tag, t, &j.ld_rem);
			fb_xfer(mf, c.fb_mem, 0x1800000 + j.tile * 4096, j.ld_c, false, tag, t, &j.ld_rem);
			fb_xfer(mf, c.fb_mem, 0x1C00000 + j.tile * 4096, j.ld_z, false, tag, t, &j.ld_rem);
			fb_out += j.ld_rem;
			(c.fb_mem ? st.sd_fb_rd : st.dd_fb_rd) += j.ld_c + j.ld_z;
			st.fb_ld_c += j.ld_c;
			st.fb_ld_z += j.ld_z;
			if (j.ld_c)
			{
				st.fb_st_c_used += M.st_pend[j.tile][0];
				M.st_pend[j.tile][0] = 0;
			}
			if (j.ld_z)
			{
				st.fb_st_z_used += M.st_pend[j.tile][1];
				M.st_pend[j.tile][1] = 0;
			}
			st.tile_visits++;
			kl++;
			prog = true;
		}
		//the front : pixels -> queue entries
		for (int r = 0; r < c.tsp_rate && kf < n; r++)
		{
			tjob& j = J[kf];
			if (kl <= kf || j.ld_rem)
			{
				w_fb = true;
				break;
			}
			if (pf >= j.px.size())
			{
				kf++;
				pf = 0;
				gi = 0;
				r--;
				prog = true;
				continue;
			}
			const gxs_px& p = j.px[pf];
			if (gi == 0)
			{
				if (p.avail > t)
				{
					w_isp = true;
					break;
				}
				if (t < front_next)
					break;
				ind_seq = -1;
			}
			if (tail - head >= Q)
			{
				w_full = true;
				break;
			}
			qent& e = ring[tail % Q];
			e.nl = e.got = 0;
			e.known = t;
			e.dep_on = -1;
			e.job = (uint32_t)kf;
			e.served = false;
			e.ind = false;
			if (p.ng)
			{
				const gxs_grp& g = j.g[p.g0 + gi];
				e.nl = gxs_lines(g, M.lsh, e.line);
				e.ind = (g.flags & GXT_F_IND) != 0;
				st.grp++;
				st.lines += e.nl;
				if ((g.flags & GXT_F_DEP) && !c.dep_ign && ind_seq >= 0)
				{
					st.grp_dep++;
					if (ind_seq < head || ring[ind_seq % Q].served)
						e.known = ind_t[ind_seq & 4095] + c.dep_lat;
					else
					{
						e.known = INF;
						e.dep_on = ind_seq;
					}
				}
				if (e.ind)
					ind_seq = tail;
			}
			if (gi == 0)
			{
				pix_start = t;
				st.px++;
			}
			tail++;
			gi++;
			prog = true;
			if (gi >= std::max(1u, p.ng))
			{
				front_next = std::max(pix_start + p.cost, t + 1);
				pf++;
				gi = 0;
			}
		}
		//serve : the indirect port (indirect stage samples , in order among themselves , ahead of the direct
		//samples that depend on them) , then the direct port (in order , or any ready entry w/ hit under miss)
		int nserv = 0;
		auto serve = [&](int64_t s) {
			qent& e = ring[s % Q];
			e.served = true;
			J[e.job].served++;
			for (uint32_t i = 0; i < e.nl; i++)
			{
				M.tc.touch(e.line[i]);
				if (!pfl.empty() && pfl.erase(e.line[i]))
					st.pf_used++;
			}
			if (e.ind)
			{
				ind_t[s & 4095] = t;
				for (int64_t u = s + 1; u < tail; u++)
					if (ring[u % Q].dep_on == s)
					{
						ring[u % Q].known = t + c.dep_lat;
						ring[u % Q].dep_on = -1;
					}
			}
		};
		int64_t hi = -1, h = -1;//the oldest unserved indirect / direct entries
		for (int64_t s = head; s < tail && (hi < 0 || h < 0); s++)
		{
			const qent& e = ring[s % Q];
			if (e.served)
				continue;
			if (e.ind && hi < 0)
				hi = s;
			if (!e.ind && h < 0)
				h = s;
		}
		if (hi >= 0 && ring[hi % Q].known <= t && ready(ring[hi % Q]))
		{
			serve(hi);
			nserv++;
		}
		bool blocked = false;//the direct head waits
		for (int64_t s = h < 0 ? tail : h, k = 0; s < tail && k < c.q_hits; s++)
		{
			qent& e = ring[s % Q];
			if (e.served || e.ind)
				continue;
			if (e.known <= t && ready(e))
			{
				serve(s);
				nserv++;
				k++;
			}
			else
			{
				if (s == h)
					blocked = true;
				if (!c.q_hum)
					break;
			}
		}
		while (head < tail && ring[head % Q].served)
			head++;
		served_any = nserv > 0;
		prog |= served_any;
		//misses : the oldest entries' (demand , the indirect one first) , then the walker's (prefetch) , one
		//request a clock
		bool iss = false;
		for (int64_t x : { hi, h })
		{
			if (c.q_ideal || iss || x < 0 || dem_out >= c.q_dem)
				continue;
			qent& e = ring[x % Q];
			if (e.served || e.known > t)
				continue;
			for (uint32_t i = 0; i < e.nl && !iss; i++)
				if (!(e.got >> i & 1) && !M.tc.has(e.line[i]) && !pending(e.line[i]))
				{
					issue(e.line[i], false);
					iss = true;
				}
		}
		if (h < 0)
			h = tail;
		if (!c.q_ideal && !iss && (c.q_hum || c.q_walk || blocked) && pf_out < c.q_pf && c.q_look > 0)
		{
			if (wp <= h)
				wp = h + 1;
			for (int pr = 0; pr < c.q_probe && wp < tail && wp <= h + c.q_look && !iss; pr++)
			{
				qent& e = ring[wp % Q];
				if (!e.served && e.known <= t)
					for (uint32_t i = 0; i < e.nl && !iss; i++)
						if (!M.tc.has(e.line[i]) && !pending(e.line[i]))
						{
							issue(e.line[i], true);
							iss = true;
						}
				if (!iss)
					wp++;
			}
		}
		prog |= iss;
		//tile ends : stores , fused copies
		while (ke < n && (ke < kf || (ke == kf && kl > kf && !J[ke].ld_rem && pf >= J[ke].px.size())) && J[ke].served == J[ke].nent)
		{
			tjob& j = J[ke];
			j.ended = true;
			uint32_t tag = 0x80000000 | (uint32_t)ke << 2 | 1;
			fb_xfer(mf, c.fb_mem, 0x1800000 + j.tile * 4096, j.st_c, true, tag, t, &j.st_rem);
			fb_xfer(mf, c.fb_mem, 0x1C00000 + j.tile * 4096, j.st_z, true, tag, t, &j.st_rem);
			fb_out += j.st_rem;
			(c.fb_mem ? st.sd_fb_wr : st.dd_fb_wr) += j.st_c + j.st_z;
			st.fb_st_c += j.st_c;
			st.fb_st_z += j.st_z;
			M.st_pend[j.tile][0] = j.st_c;
			M.st_pend[j.tile][1] = j.st_z;
			if (j.cp_w)
			{
				int r = 0;
				fb_xfer(&M.m[0], 0, cp->dst + j.tile * 4096, j.cp_w, true, 0x80000000 | (uint32_t)ke << 2 | 2, t, &r);
				fb_out += r;
				st.dd_copy_wr += j.cp_w;
			}
			M.tstate[j.tile] = (uint8_t)j.nstate;
			if (j.nstate == 1)
				M.st_pend[j.tile][0] = M.st_pend[j.tile][1] = 0;
			ke++;
			prog = true;
		}
		if (ke == n && fb_out == 0 && head == tail)
			break;
		//time
		double dt = 1;
		if (!prog)
		{
			double nx = INF;
			for (int mi = 0; mi < 2; mi++)
				nx = std::min(nx, M.m[mi].next_event());
			if (kf < n && front_next > t)
				nx = std::min(nx, front_next);
			if (kf < n && kl > kf && pf < J[kf].px.size() && J[kf].px[pf].avail > t)
				nx = std::min(nx, J[kf].px[pf].avail);
			for (int64_t s = head; s < tail; s++)
				if (!ring[s % Q].served && ring[s % Q].known > t && ring[s % Q].known < INF)
					nx = std::min(nx, ring[s % Q].known);
			if (nx >= INF)
			{
				fprintf(stderr, "gx_study: %s : the model is stuck (window of %zu tiles , tile %zu/%zu)\n", c.name, n, ke, n);
				exit(1);
			}
			dt = std::max(1.0, ceil(nx) - t);
		}
		if (w_full)
			st.c_front += dt;
		if (!served_any)
		{
			if (h < tail)
				(ring[h % Q].known > t ? st.c_dep : st.c_tsp_stall) += dt;
			else if (hi >= 0)
				(ring[hi % Q].known > t ? st.c_dep : st.c_tsp_stall) += dt;
			else if (w_fb || (kf >= n && ke < n))
				st.c_fb += dt;
			else if (w_isp)
				st.c_isp += dt;
		}
		t += dt;
	}
	M.t = t;
	if (cp)
		copy_after(cp, fuse ? fused : nullptr);
}

void gxs_sim::frame(const gxs_frame& fr)
{
	gxs_run R = { this, &fr };
	double t0 = t, b0 = m[0].busy, b1 = m[1].busy;
	std::vector<uint32_t> wd;
	auto end = [&](const gxt_copy* cp) {
		if (!wd.empty())
			R.window(wd, cp);
		else if (cp)
			R.copy_after(cp, nullptr);
		wd.clear();
	};
	for (const gxs_op& o : fr.ops)
	{
		switch (o.kind)
		{
		case GXS_DRAW:
			wd.push_back(o.i);
			break;
		case GXS_SYNC:
			s.syncs++;
			s.syncs_k[o.i & GXS_SY_KIND]++;
			s.syncs_obs += (o.i & GXS_SY_OBS) != 0;
			if (c.b_sync == 1 || (c.b_sync == 2 && (o.i & GXS_SY_OBS)))
				end(nullptr);
			break;
		case GXS_INVAL:
			inval_pend = true;
			if (c.b_inval)
				end(nullptr);
			break;
		case GXS_COPY:
			end(&fr.copies[o.i]);
			break;
		case GXS_EFB:
			end(nullptr);
			break;
		case GXS_RESET:
			end(nullptr);
			memset(tstate, 1, sizeof(tstate));
			break;
		case GXS_LOAD:
			s.pre_b += o.i;
			break;
		}
	}
	end(nullptr);
	s.frames++;
	s.cyc += t - t0;
	s.dd_busy += m[0].busy - b0;
	s.sd_busy += m[1].busy - b1;
}
