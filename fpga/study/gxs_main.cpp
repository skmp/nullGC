//gx_study [options] trace.gxt ... : replays sw renderer traces through the tile engine model (gxs_sim.h) for a
//set of configs , prints one csv row per (trace , config) w/ per frame averages
//  --cfg name:k=v,k=v   a config (defaults : gxs_cfg_default , the polly2 style queue , textures in ddr3)
//  --preset name        a predefined set (tex , sys , lat , fb , ind , misc , all)
//  --cache              also the functional cache sweep (hit rates vs size , line , ways)
//  --frames n           at most n frames a trace
//  --warm n             the first n frames only warm the model up (caches , tile states) , default 1
//  --check              the model's invariants over all configs , prints "gx_study: check : n problems"
//  --selftest           checks the memory and cache models , exits
#include "gxs_sim.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <algorithm>
#include <unordered_set>

void gxs_cfg_default(gxs_cfg* c)
{
	memset(c, 0, sizeof(*c));
	strcpy(c->name, "base");
	c->clk = 100;
	c->tex_mem = 0;
	c->fb_mem = 1;
	c->sd_clk = 100;
	c->sd_ovh = 1;
	c->dd_lat = 160;
	c->dd_spread = 80;
	c->dd_tail_p = 0.05;
	c->dd_tail = 320;
	c->dd_out = 16;
	c->c_kb = 32;
	c->c_line = 32;
	c->c_ways = 1;
	c->q_depth = 32;
	c->q_look = 32;
	c->q_probe = 1;
	c->q_pf = 4;
	c->q_dem = 4;
	c->q_hits = 1;
	c->dep_lat = 4;
	c->tsp_rate = 1;
	c->tev_clk = 1;
	c->isp_setup = 4;
	c->hsr = 1;
	c->batch = 64;
	c->fb_bpp = 4;
	c->fb_skip_clear = 1;
	c->fb_cover = 1;
	c->fb_fuse = 1;
	c->b_sync = 1;
	c->cmd = 1;
	c->st_slots = 4;
}

bool gxs_cfg_set(gxs_cfg* c, const char* kvs)
{
	std::string all(kvs);
	size_t p = 0;
	while (p < all.size())
	{
		size_t e = all.find(',', p);
		if (e == std::string::npos)
			e = all.size();
		std::string kv = all.substr(p, e - p);
		p = e + 1;
		size_t eq = kv.find('=');
		if (eq == std::string::npos)
			return false;
		std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
		double d = atof(v.c_str());
		int i = (int)d;
		if (k == "tex" || k == "fb")
			(k == "tex" ? c->tex_mem : c->fb_mem) = v == "sd" ? 1 : 0;
#define D(n, f) else if (k == n) c->f = d;
#define I(n, f) else if (k == n) c->f = i;
		D("clk", clk)
		D("sd_clk", sd_clk)
		I("sd_ovh", sd_ovh)
		D("dd_lat", dd_lat)
		D("dd_spread", dd_spread)
		D("dd_tail_p", dd_tail_p)
		D("dd_tail", dd_tail)
		I("dd_out", dd_out)
		D("dd_busy", dd_busy)
		I("kb", c_kb)
		I("line", c_line)
		I("ways", c_ways)
		I("q", q_depth)
		I("look", q_look)
		I("probe", q_probe)
		I("pf", q_pf)
		I("dem", q_dem)
		I("hits", q_hits)
		I("hum", q_hum)
		I("walk", q_walk)
		I("ideal", q_ideal)
		I("dep_lat", dep_lat)
		I("dep_ign", dep_ign)
		I("tsp", tsp_rate)
		I("tev", tev_clk)
		I("isp", isp_setup)
		I("hsr", hsr)
		I("batch", batch)
		I("order", order)
		I("synth", synth_ind)
		I("bpp", fb_bpp)
		I("skip", fb_skip_clear)
		I("cover", fb_cover)
		I("fuse", fb_fuse)
		I("dirty", fb_dirty)
		I("fbi", fb_ideal)
		I("b_sync", b_sync)
		I("b_inval", b_inval)
		I("cmd", cmd)
		I("st_slots", st_slots)
#undef D
#undef I
		else return false;
	}
	if (c->tsp_rate < 1)
		c->tsp_rate = 1;
	if (c->tev_clk < 1)
		c->tev_clk = 1;
	if (c->q_hits < 1)
		c->q_hits = 1;
	if (c->batch < 1)
		c->batch = 1;
	return true;
}

//presets : name:settings
//tex : texturing alone (no frame buffer / copy traffic) , placement x queue
static const char* p_tex[] = {
	"t_noq_dd:fbi=1,q=1,look=0",//blocking , one miss at a time
	"t_polly2_dd:fbi=1",//polly2 main : 32 deep , in order , walker while the head waits , 32 KB direct mapped 32 B lines
	"t_walk_dd:fbi=1,walk=1",//+ the walker runs all the time
	"t_hum_dd:fbi=1,hum=1",//+ hit under miss (serve ready entries behind a miss)
	"t_hum64_dd:fbi=1,hum=1,q=64,look=64,pf=8",
	"t_hum_dd_busy50:fbi=1,hum=1,dd_busy=0.5",//half the port taken by others
	"t_hum_dd_l320:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640",
	"t_polly2_sd100:fbi=1,tex=sd",
	"t_hum_sd100:fbi=1,tex=sd,hum=1",
	"t_hum_sd133:fbi=1,tex=sd,hum=1,sd_clk=133",
	"t_hum_sd167:fbi=1,tex=sd,hum=1,sd_clk=167",
	"t_ideal:fbi=1,ideal=1",//no misses : the floor
	0,
};
//sys : textures and the frame buffer together
static const char* p_sys[] = {
	"s_hyp:hum=1",//textures in ddr3 , fb tiles in sdram 100 MHz
	"s_hyp_sd133:hum=1,sd_clk=133",
	"s_sd100:hum=1,tex=sd",//both in sdram
	"s_sd133:hum=1,tex=sd,sd_clk=133",
	"s_sd167:hum=1,tex=sd,sd_clk=167",
	"s_dd:hum=1,fb=dd",//both in ddr3 (one 64 bit port)
	"s_texsd133_fbdd:hum=1,tex=sd,sd_clk=133,fb=dd",
	"s_hyp_texideal:ideal=1",//the frame buffer's share alone
	"s_hyp_lazy:hum=1,b_sync=0",//syncs don't end windows (an optimistic bound)
	"s_sd133_lazy:hum=1,tex=sd,sd_clk=133,b_sync=0",
	"s_dd_lazy:hum=1,fb=dd,b_sync=0",
	"s_hyp_lazy_texideal:ideal=1,b_sync=0",
	"s_hyp_obs:hum=1,b_sync=2",//only the syncs the cpu observes end windows (early ack of the rest)
	"s_dd_obs:hum=1,fb=dd,b_sync=2",
	"s_v01:hum=1,fuse=0,cover=0",//COMMANDS.md v0.1 : no fused copy , no load skip under a covering draw , every sync a blocking fence
	"s_v01_dd:hum=1,fuse=0,cover=0,fb=dd",
	"s_hyp_nocmd:hum=1,cmd=0",//w/o the command stream reads
	"s_dd_nocmd:hum=1,fb=dd,cmd=0",
	0,
};
//lat : ddr3 latency x lookahead (texturing alone , hit under miss)
static const char* p_lat[] = {
	"l80_k0:fbi=1,hum=1,dd_lat=80,dd_spread=40,dd_tail=160,look=0",
	"l80_k8:fbi=1,hum=1,dd_lat=80,dd_spread=40,dd_tail=160,look=8",
	"l80_k16:fbi=1,hum=1,dd_lat=80,dd_spread=40,dd_tail=160,look=16",
	"l80_k32:fbi=1,hum=1,dd_lat=80,dd_spread=40,dd_tail=160,look=32",
	"l160_k0:fbi=1,hum=1,look=0",
	"l160_k8:fbi=1,hum=1,look=8",
	"l160_k16:fbi=1,hum=1,look=16",
	"l160_k32:fbi=1,hum=1,look=32",
	"l160_k64:fbi=1,hum=1,look=64,q=64,pf=8",
	"l320_k0:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640,look=0",
	"l320_k16:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640,look=16",
	"l320_k32:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640,look=32",
	"l320_k64:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640,look=64,q=64,pf=8",
	"l320_k128:fbi=1,hum=1,dd_lat=320,dd_spread=160,dd_tail=640,look=128,q=128,pf=16",
	"l640_k32:fbi=1,hum=1,dd_lat=640,dd_spread=320,dd_tail=1280,look=32",
	"l640_k64:fbi=1,hum=1,dd_lat=640,dd_spread=320,dd_tail=1280,look=64,q=64,pf=8",
	"l640_k128:fbi=1,hum=1,dd_lat=640,dd_spread=320,dd_tail=1280,look=128,q=128,pf=16",
	"l640_k256:fbi=1,hum=1,dd_lat=640,dd_spread=320,dd_tail=1280,look=256,q=256,pf=32",
	0,
};
//fb : frame buffer policies (textures in ddr3 , fb tiles in sdram 100 MHz unless said)
static const char* p_fb[] = {
	"fb_naive:hum=1,skip=0,cover=0,fuse=0",//load + store everything , copies read memory
	"fb_skip:hum=1,cover=0,fuse=0",//cleared tiles are not loaded
	"fb_skipcov:hum=1,fuse=0",//+ no load under a full tile overwrite
	"fb_fused:hum=1",//+ copies read the tile buffer at the window end (the default)
	"fb_fused_dirty:hum=1,dirty=1",//+ only written 32 byte chunks stored
	"fb_fused_bpp3:hum=1,bpp=3",//packed 24 bit colour / z
	"fb_strict:hum=1,b_inval=1",//invalidates end windows too
	"fb_lazy:hum=1,b_sync=0",//syncs don't end windows
	"fb_obs:hum=1,b_sync=2",//only observed syncs end windows
	"fb_naive_sd133:hum=1,skip=0,cover=0,fuse=0,sd_clk=133",
	"fb_naive_lazy:hum=1,skip=0,cover=0,fuse=0,b_sync=0",
	0,
};
//ind : indirect texturing (real : swiss ; synthetic : every textured pixel gets a bump map fetch first)
static const char* p_ind[] = {
	"i_dd:fbi=1,hum=1",
	"i_dd_ign:fbi=1,hum=1,dep_ign=1",//dependent addresses known early : the reference
	"i_dd_p2:fbi=1",
	"i_dd_p2_ign:fbi=1,dep_ign=1",
	"i_sd133:fbi=1,tex=sd,sd_clk=133,hum=1",
	"i_sd133_ign:fbi=1,tex=sd,sd_clk=133,hum=1,dep_ign=1",
	"y_dd:fbi=1,hum=1,synth=1",
	"y_dd_ign:fbi=1,hum=1,synth=1,dep_ign=1",
	"y_dd_l320:fbi=1,hum=1,synth=1,dd_lat=320,dd_spread=160,dd_tail=640",
	"y_dd_l320_ign:fbi=1,hum=1,synth=1,dd_lat=320,dd_spread=160,dd_tail=640,dep_ign=1",
	"y_dd_p2:fbi=1,synth=1",
	"y_sd133:fbi=1,tex=sd,sd_clk=133,hum=1,synth=1",
	"y_sd133_ign:fbi=1,tex=sd,sd_clk=133,hum=1,synth=1,dep_ign=1",
	"y_ideal:fbi=1,ideal=1,synth=1",
	//the indirect texel -> dependent address latency (decode , indirect matrix , address)
	"i_dd_dl12:fbi=1,hum=1,dep_lat=12",
	"i_dd_dl24:fbi=1,hum=1,dep_lat=24",
	"i_dd_dl40:fbi=1,hum=1,dep_lat=40",
	"y_dd_dl12:fbi=1,hum=1,synth=1,dep_lat=12",
	"y_dd_dl24:fbi=1,hum=1,synth=1,dep_lat=24",
	"y_dd_dl40:fbi=1,hum=1,synth=1,dep_lat=40",
	0,
};
//misc : shading order , tev rate , cache shape , clocks
static const char* p_misc[] = {
	"m_base:fbi=1,hum=1",
	"m_hsr0:fbi=1,hum=1,hsr=0",
	"m_batch16:fbi=1,hum=1,batch=16",
	"m_batch256:fbi=1,hum=1,batch=256",
	"m_serp:fbi=1,hum=1,order=1",
	"m_zorder:fbi=1,hum=1,order=2",
	"m_tev16:fbi=1,hum=1,tev=16",//all tev stages in one clock
	"m_kb8:fbi=1,hum=1,kb=8",
	"m_kb16:fbi=1,hum=1,kb=16",
	"m_kb64:fbi=1,hum=1,kb=64",
	"m_kb16_w2:fbi=1,hum=1,kb=16,ways=2",
	"m_line64:fbi=1,hum=1,line=64",
	"m_hits2:fbi=1,hum=1,hits=2,tsp=2",//two groups a clock
	"m_clk133:fbi=1,hum=1,clk=133",
	"m_sd133_kb64_w2:fbi=1,tex=sd,sd_clk=133,hum=1,kb=64,ways=2",
	0,
};

static void add(std::vector<gxs_cfg>& v, const char* spec)
{
	gxs_cfg c;
	gxs_cfg_default(&c);
	const char* col = strchr(spec, ':');
	size_t nl = col ? (size_t)(col - spec) : strlen(spec);
	if (nl >= sizeof(c.name))
		nl = sizeof(c.name) - 1;
	memcpy(c.name, spec, nl);
	c.name[nl] = 0;
	if (col && col[1] && !gxs_cfg_set(&c, col + 1))
	{
		fprintf(stderr, "gx_study: bad config %s\n", spec);
		exit(2);
	}
	v.push_back(c);
}

static void preset(std::vector<gxs_cfg>& v, const char* n)
{
	bool a = strcmp(n, "all") == 0, any = false;
	struct
	{
		const char* n;
		const char** l;
	} ps[] = { { "tex", p_tex }, { "sys", p_sys }, { "lat", p_lat }, { "fb", p_fb }, { "ind", p_ind }, { "misc", p_misc } };
	for (auto& p : ps)
		if (a || strcmp(n, p.n) == 0)
		{
			any = true;
			for (const char** s = p.l; *s; s++)
				add(v, *s);
		}
	if (!any)
	{
		fprintf(stderr, "gx_study: no preset %s\n", n);
		exit(2);
	}
}

//---- the functional cache sweep : line accesses in tsp order (the base config's streams) through many caches
static const int sw_kb[] = { 2, 4, 8, 16, 32, 64, 128, 256 };
static const int sw_line[] = { 32, 64, 128 };
static const int sw_ways[] = { 1, 2, 4, 8 };
#define SW_NKB 8
#define SW_NL 3
#define SW_NW 4
struct gxs_sweep
{
	gxs_cfg c;
	gxs_cache cc[SW_NL][SW_NKB][SW_NW];
	uint64_t acc[SW_NL], miss[SW_NL][SW_NKB][SW_NW], comp[SW_NL];
	std::unordered_set<uint32_t> seen[SW_NL];//since the last flush
	bool inval;
	uint64_t frames;
	void init(const gxs_cfg& b)
	{
		c = b;
		for (int l = 0; l < SW_NL; l++)
		{
			for (int k = 0; k < SW_NKB; k++)
				for (int w = 0; w < SW_NW; w++)
				{
					cc[l][k][w].init(sw_kb[k] * 1024, sw_line[l], sw_ways[w]);
					miss[l][k][w] = 0;
				}
			acc[l] = comp[l] = 0;
		}
		inval = true;
		frames = 0;
	}
	void window(const gxs_frame& fr, const std::vector<uint32_t>& wd)
	{
		if (inval)
		{
			for (int l = 0; l < SW_NL; l++)
			{
				seen[l].clear();
				for (int k = 0; k < SW_NKB; k++)
					for (int w = 0; w < SW_NW; w++)
						cc[l][k][w].flush();
			}
			inval = false;
		}
		bool touched[340] = {};
		for (uint32_t di : wd)
			for (const gxs_tl& tl : fr.draws[di].tl)
				touched[tl.tile] = true;
		std::vector<uint32_t> order;
		gxs_tile_order(c.order, touched, order);
		std::vector<gxs_px> px;
		std::vector<gxs_grp> g;
		std::vector<uint32_t> syn;
		uint32_t ln[16];
		for (uint32_t tile : order)
		{
			double ie;
			gxs_tile_stream(c, fr, wd, tile, px, g, syn, 0, &ie);
			for (const gxs_grp& x : g)
				for (int l = 0; l < SW_NL; l++)
				{
					int sh = 5 + l;//sw_line
					uint32_t n = gxs_lines(x, sh, ln);
					acc[l] += n;
					for (uint32_t i = 0; i < n; i++)
					{
						if (seen[l].insert(ln[i]).second)
							comp[l]++;
						for (int k = 0; k < SW_NKB; k++)
							for (int w = 0; w < SW_NW; w++)
							{
								gxs_cache& ch = cc[l][k][w];
								if (ch.has(ln[i]))
									ch.touch(ln[i]);
								else
								{
									miss[l][k][w]++;
									ch.fill(ln[i]);
								}
							}
					}
				}
		}
	}
	//a copy to a texture : the lines it overwrote are gone (and new data : a compulsory miss again)
	void copied(const gxt_copy& cp)
	{
		uint32_t all = (uint32_t)(cp.w * cp.h * gxs_copy_bpp(cp));
		if (cp.xfb || !all)
			return;
		for (int l = 0; l < SW_NL; l++)
		{
			int sh = 5 + l;
			uint32_t l0 = cp.dst >> sh, l1 = (cp.dst + all + (1u << sh) - 1) >> sh;
			for (uint32_t x = l0; x < l1; x++)
				seen[l].erase(x);
			for (int k = 0; k < SW_NKB; k++)
				for (int w = 0; w < SW_NW; w++)
					cc[l][k][w].inval_range(l0, l1);
		}
	}
	void clear_stats()
	{
		memset(acc, 0, sizeof(acc));
		memset(miss, 0, sizeof(miss));
		memset(comp, 0, sizeof(comp));
		frames = 0;
	}
	void frame(const gxs_frame& fr)
	{
		std::vector<uint32_t> wd;
		for (const gxs_op& o : fr.ops)
		{
			bool end = o.kind == GXS_COPY || o.kind == GXS_EFB || o.kind == GXS_RESET || (o.kind == GXS_SYNC && c.b_sync) || (o.kind == GXS_INVAL && c.b_inval);
			if (o.kind == GXS_DRAW)
				wd.push_back(o.i);
			if (o.kind == GXS_INVAL)
				inval = true;
			if (end && !wd.empty())
			{
				window(fr, wd);
				wd.clear();
			}
			if (o.kind == GXS_COPY)
				copied(fr.copies[o.i]);
		}
		if (!wd.empty())
			window(fr, wd);
		frames++;
	}
};

static void print_hdr()
{
	printf("prog,cfg,frames,mcyc,fps,stall_pct,dep_pct,front_pct,fb_pct,isp_pct,copy_pct,px,grp,grp_dep,lines,hit_pct,"
	       "miss,pf,pf_used,flushes,windows,tile_visits,dd_tex_kb,sd_tex_kb,dd_fb_kb,sd_fb_kb,dd_copy_kb,fb_copy_rd_kb,"
	       "fb_ld_c_kb,fb_ld_z_kb,fb_st_c_kb,fb_st_z_kb,fb_st_used_kb,dd_util_pct,sd_util_pct,pre_kb,dd_list_kb,dd_prim_kb,"
	       "dd_state_kb,syncs,syncs_obs,sy_finish,sy_token,sy_token_int\n");
}

static void print_row(const char* prog, const gxs_sim& m)
{
	const gxs_stat& s = m.s;
	double f = s.frames ? (double)s.frames : 1, cyc = s.cyc > 0 ? s.cyc : 1;
	auto kb = [&](uint64_t b) { return b / f / 1024; };
	printf("%s,%s,%llu,%.4f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.0f,%.0f,%.0f,%.0f,%.2f,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,"
	       "%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
	       prog, m.c.name, (unsigned long long)s.frames, s.cyc / f / 1e6, m.c.clk * 1e6 / (s.cyc / f), 100 * s.c_tsp_stall / cyc,
	       100 * s.c_dep / cyc, 100 * s.c_front / cyc, 100 * s.c_fb / cyc, 100 * s.c_isp / cyc, 100 * s.c_copy / cyc, s.px / f,
	       s.grp / f, s.grp_dep / f, s.lines / f, s.lines ? 100.0 * (1 - (double)s.miss / s.lines) : 100.0, s.miss / f, s.pf / f, s.pf_used / f,
	       s.flushes / f, s.windows / f, s.tile_visits / f, kb(s.dd_tex), kb(s.sd_tex), kb(s.dd_fb_rd + s.dd_fb_wr),
	       kb(s.sd_fb_rd + s.sd_fb_wr), kb(s.dd_copy_wr), kb(s.fb_copy_rd), kb(s.fb_ld_c), kb(s.fb_ld_z), kb(s.fb_st_c),
	       kb(s.fb_st_z), kb(s.fb_st_c_used + s.fb_st_z_used), 100 * s.dd_busy / cyc, 100 * s.sd_busy / cyc, kb(s.pre_b),
	       kb(s.dd_list), kb(s.dd_prim), kb(s.dd_state), s.syncs / f, s.syncs_obs / f, s.syncs_k[0] / f, s.syncs_k[1] / f,
	       s.syncs_k[2] / f);
}

static void print_sweep(const char* prog, const gxs_sweep& w)
{
	double f = w.frames ? (double)w.frames : 1;
	for (int l = 0; l < SW_NL; l++)
		for (int k = 0; k < SW_NKB; k++)
			for (int x = 0; x < SW_NW; x++)
				printf("%s,cache,%d,%d,%d,%.0f,%.0f,%.3f,%.1f,%.1f\n", prog, sw_line[l], sw_kb[k], sw_ways[x], w.acc[l] / f,
				       w.miss[l][k][x] / f, w.acc[l] ? 100.0 * (1 - (double)w.miss[l][k][x] / w.acc[l]) : 100.0,
				       w.miss[l][k][x] * sw_line[l] / f / 1024, w.comp[l] * sw_line[l] / f / 1024);
}

//invariants : every config saw the same frames ; configs that shade the same way and cut the same windows (hsr
//batches don't cross them) shade the same pixels and groups ; no misses -> no stalls or fills ; fills = misses ;
//frame buffer bytes add up ; stall clocks fit in the frame clocks
static int check_sims(const char* prog, const std::vector<gxs_sim*>& sims, long nf)
{
	int n = 0;
#define BAD(...)                                \
	do                                          \
	{                                           \
		n++;                                    \
		printf("gx_study: check : %s : ", prog); \
		printf(__VA_ARGS__);                    \
	} while (0)
	if (nf < 1)
		BAD("no frames\n");
	for (size_t i = 0; i < sims.size(); i++)
	{
		const gxs_sim& a = *sims[i];
		const gxs_stat& s = a.s;
		if ((long)s.frames != nf)
			BAD("%s : %llu frames\n", a.c.name, (unsigned long long)s.frames);
		if (a.c.q_ideal && (s.c_tsp_stall > 0 || s.dd_tex + s.sd_tex))
			BAD("%s : ideal texturing w/ stalls / fills\n", a.c.name);
		if (s.dd_fb_rd + s.dd_fb_wr + s.sd_fb_rd + s.sd_fb_wr != s.fb_ld_c + s.fb_ld_z + s.fb_st_c + s.fb_st_z + s.fb_copy_rd)
			BAD("%s : frame buffer bytes don't add up\n", a.c.name);
		if (s.fb_st_c_used + s.fb_st_z_used > s.fb_st_c + s.fb_st_z)
			BAD("%s : more store bytes used than stored\n", a.c.name);
		uint64_t fill = (s.dd_tex + s.sd_tex) >> a.lsh;
		if (fill != s.miss || s.pf > s.miss || s.pf_used > s.pf)
			BAD("%s : fills %llu , misses %llu , prefetches %llu used %llu\n", a.c.name, (unsigned long long)fill,
			    (unsigned long long)s.miss, (unsigned long long)s.pf, (unsigned long long)s.pf_used);
		if (s.syncs_obs > s.syncs || s.syncs_k[0] + s.syncs_k[1] + s.syncs_k[2] + s.syncs_k[3] != s.syncs)
			BAD("%s : sync counts\n", a.c.name);
		if ((!a.c.cmd || a.c.fb_ideal) && s.dd_list + s.dd_prim + s.dd_state)
			BAD("%s : command stream bytes w/o the command stream\n", a.c.name);
		if (a.c.cmd && !a.c.fb_ideal && s.px && !s.dd_list)
			BAD("%s : pixels w/o tile lists\n", a.c.name);
		if (s.cyc <= 0 || s.c_tsp_stall + s.c_dep + s.c_fb + s.c_isp + s.c_copy > s.cyc * 1.0001)
			BAD("%s : stall clocks exceed the frame clocks\n", a.c.name);
		for (size_t j = 0; j < i; j++)
		{
			const gxs_sim& b = *sims[j];
			if (a.c.hsr != b.c.hsr || a.c.batch != b.c.batch || a.c.synth_ind != b.c.synth_ind || a.c.tsp_rate != b.c.tsp_rate || a.c.tev_clk != b.c.tev_clk || a.c.b_sync != b.c.b_sync || a.c.b_inval != b.c.b_inval)
				continue;
			if (a.s.px != b.s.px || a.s.grp != b.s.grp || (a.c.c_line == b.c.c_line && a.s.lines != b.s.lines))
				BAD("%s vs %s : different shading work\n", a.c.name, b.c.name);
		}
	}
#undef BAD
	return n;
}

int main(int argc, char** argv)
{
	std::vector<gxs_cfg> cfgs;
	std::vector<const char*> files;
	bool sweep = false, check = false;
	int probs = 0;
	long maxf = 1 << 30, warm = 1;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--cfg") == 0 && i + 1 < argc)
			add(cfgs, argv[++i]);
		else if (strcmp(argv[i], "--preset") == 0 && i + 1 < argc)
			preset(cfgs, argv[++i]);
		else if (strcmp(argv[i], "--cache") == 0)
			sweep = true;
		else if (strcmp(argv[i], "--check") == 0)
			check = true;
		else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
			maxf = atol(argv[++i]);
		else if (strcmp(argv[i], "--warm") == 0 && i + 1 < argc)
			warm = atol(argv[++i]);
		else if (strcmp(argv[i], "--selftest") == 0)
		{
			gxs_selftest();
			return 0;
		}
		else if (argv[i][0] == '-')
		{
			fprintf(stderr, "gx_study: unknown option %s\n", argv[i]);
			return 2;
		}
		else
			files.push_back(argv[i]);
	}
	if (files.empty())
	{
		printf("usage: gx_study [--cfg name:k=v,..] [--preset tex|sys|lat|fb|ind|misc|all] [--cache] [--frames n] trace.gxt ...\n"
		       "       gx_study --selftest\n");
		return 2;
	}
	if (cfgs.empty() && !sweep)
		add(cfgs, "base:");
	print_hdr();
	if (sweep)
		printf("prog,cache,line,kb,ways,lines,miss,hit_pct,miss_kb,compulsory_kb\n");
	for (const char* path : files)
	{
		gxs_reader rd;
		if (!gxs_open(&rd, path))
		{
			fprintf(stderr, "gx_study: can't open %s\n", path);
			return 1;
		}
		std::string prog(path);
		size_t sl = prog.find_last_of('/');
		if (sl != std::string::npos)
			prog = prog.substr(sl + 1);
		if (prog.size() > 4 && prog.substr(prog.size() - 4) == ".gxt")
			prog.resize(prog.size() - 4);
		std::vector<gxs_sim*> sims;
		for (const gxs_cfg& c : cfgs)
		{
			sims.push_back(new gxs_sim());
			sims.back()->init(c);
		}
		gxs_sweep* sw = 0;
		if (sweep)
		{
			gxs_cfg b;
			gxs_cfg_default(&b);
			sw = new gxs_sweep();
			sw->init(b);
		}
		gxs_frame fr;
		long nf = 0;
		while (nf < maxf && gxs_frame_read(&rd, &fr))
		{
			//only whole frames (the trace starts right after an xfb copy , ends w/ one)
			if (!fr.xfb)
				break;
			for (gxs_sim* s : sims)
			{
				s->frame(fr);
				if (nf < warm)
					memset(&s->s, 0, sizeof(s->s));
			}
			if (sw)
			{
				sw->frame(fr);
				if (nf < warm)
					sw->clear_stats();
			}
			nf++;
		}
		gxt_close(&rd.f);
		for (gxs_sim* s : sims)
			print_row(prog.c_str(), *s);
		if (check)
			probs += check_sims(prog.c_str(), sims, nf - std::min(nf, warm));
		//a line first seen since the last flush / copy over it can't hit in any cache (copies drop lines from both)
		if (check && sw)
			for (int l = 0; l < SW_NL; l++)
				for (int k = 0; k < SW_NKB; k++)
					for (int x = 0; x < SW_NW; x++)
						if (sw->comp[l] > sw->miss[l][k][x])
						{
							printf("gx_study: check : %s : sweep %d B %d KB %d way : %llu compulsory > %llu misses\n", prog.c_str(),
							       sw_line[l], sw_kb[k], sw_ways[x], (unsigned long long)sw->comp[l], (unsigned long long)sw->miss[l][k][x]);
							probs++;
						}
		for (gxs_sim* s : sims)
			delete s;
		if (sw)
		{
			print_sweep(prog.c_str(), *sw);
			delete sw;
		}
		fflush(stdout);
	}
	if (check)
		printf("gx_study: check : %d problems\n", probs);
	return probs ? 1 : 0;
}
