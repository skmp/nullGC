//gx_study --selftest : the memory and cache models against hand computed timings (docs/fpga/BOARD.md 5.2 , 5.4)
#include "gxs_sim.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void check(bool ok, const char* what, double got, double lo, double hi)
{
	printf("selftest: %-48s %10.2f  [%g , %g]  %s\n", what, got, lo, hi, ok ? "ok" : "FAIL");
	if (!ok)
		fails++;
}
#define RANGE(what, v, lo, hi)                     \
	do                                             \
	{                                              \
		double v_ = (v);                           \
		check(v_ >= (lo) && v_ <= (hi), what, v_, lo, hi); \
	} while (0)

//issues n reads (addr(i) , bytes) at t = 0 , runs until all are done , returns the last completion
template<class F>
static double run(gxs_mem& m, int n, uint32_t bytes, F addr, bool wr = false)
{
	for (int i = 0; i < n; i++)
		m.enq(0, addr(i), bytes, wr, (uint32_t)i, 0);
	double t = 0, last = 0;
	int got = 0;
	while (got < n)
	{
		m.advance(t);
		uint32_t tag;
		while (m.done(t, &tag))
			got++;
		if (got < n)
		{
			double nx = m.next_event();
			t = nx > t + 1 ? ceil(nx) : t + 1;
		}
		last = t;
	}
	return last;
}

void gxs_selftest()
{
	gxs_mem m;
	//sdram 100 MHz , cl2 , trcd 2 : one 32 byte read : ovh 1 + act 0 , rd at +2 , data at +4 .. +20 , + 2 crossing
	m.init_sdram(100, 100, 1);
	RANGE("sdram100 one 32 B read (clocks)", run(m, 1, 32, [](int) { return 0u; }), 23, 23);
	//sequential 32 KB : near the 200 MB/s peak (refresh , turnarounds)
	m.init_sdram(100, 100, 1);
	{
		double t = run(m, 1024, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("sdram100 sequential MB/s", 32768.0 / (t / 100e6) / 1e6, 185, 200);
	}
	//same bank , a new row each : trp + trcd + cl around the 16 beats -> ~20 clocks a line (BOARD.md 5.4)
	m.init_sdram(100, 100, 1);
	{
		double t = run(m, 256, 32, [](int i) { return (uint32_t)i * 4096; });
		RANGE("sdram100 same bank row misses , clocks/line", t / 256, 19, 22);
	}
	//4 banks round robin , new rows : activates hide behind the other banks' data
	m.init_sdram(100, 100, 1);
	{
		double t = run(m, 256, 32, [](int i) { return (uint32_t)(i & 3) * 1024 + (uint32_t)(i >> 2) * 4096 * 4; });
		RANGE("sdram100 bank interleaved row misses , clocks/line", t / 256, 16, 17.5);
	}
	//133 MHz sdram under a 100 MHz engine : 266 MB/s peak
	m.init_sdram(100, 133, 1);
	{
		double t = run(m, 1024, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("sdram133 sequential MB/s", 32768.0 / (t / 100e6) / 1e6, 245, 266);
	}
	//writes then reads : turnaround
	m.init_sdram(100, 100, 1);
	{
		double t = run(m, 64, 256, [](int i) { return (uint32_t)i * 256; }, true);
		RANGE("sdram100 write 16 KB MB/s", 16384.0 / (t / 100e6) / 1e6, 185, 200);
	}
	//ddr3 , 100 MHz engine , 160 ns fixed : one 32 B read = 16 + 4 beats
	m.init_ddr3(100, 160, 0, 0, 0, 16, 0);
	RANGE("ddr3 one 32 B read (clocks)", run(m, 1, 32, [](int) { return 0u; }), 20, 20);
	//streaming w/ 16 in flight : 4 beats a line -> 800 MB/s
	m.init_ddr3(100, 160, 0, 0, 0, 16, 0);
	{
		double t = run(m, 1024, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("ddr3 16 in flight MB/s", 32768.0 / (t / 100e6) / 1e6, 760, 800);
	}
	//one in flight : a line per latency
	m.init_ddr3(100, 160, 0, 0, 0, 1, 0);
	{
		double t = run(m, 100, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("ddr3 1 in flight , clocks/line", t / 100, 19.5, 20.5);
	}
	//4 in flight : 4 lines per 20 clocks
	m.init_ddr3(100, 160, 0, 0, 0, 4, 0);
	{
		double t = run(m, 400, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("ddr3 4 in flight , clocks/line", t / 400, 4.9, 5.2);
	}
	//latency spread : mean = base 16 + spread 8 / 2 + 5 % of a 32 clock tail = 21.6
	m.init_ddr3(100, 160, 80, 0.05, 320, 1, 0);
	{
		double t = run(m, 4000, 32, [](int i) { return (uint32_t)i * 32; });
		RANGE("ddr3 spread mean latency (clocks)", t / 4000 - 4, 21.6 - 0.8, 21.6 + 0.8);
	}
	//cache : 2 way lru
	gxs_cache c;
	c.init(2 * 32 * 4, 32, 2);//4 sets
	c.fill(0);
	c.fill(4);
	c.touch(0);
	c.fill(8);//evicts 4
	RANGE("cache 2 way lru keeps the touched line", c.has(0) && !c.has(4) && c.has(8), 1, 1);
	c.inval_range(0, 1);
	RANGE("cache range invalidate", !c.has(0) && c.has(8), 1, 1);
	//lines of a group : rgba8 touches both 32 byte halves , duplicates go
	uint32_t taps[4] = { 0x1000, 0x1001, 0x1004, 0x1100 }, l[16];
	gxs_grp g = { taps, 0, 4, 6, GXT_F_LIN };
	RANGE("rgba8 group lines (32 B)", gxs_lines(g, 5, l), 4, 4);
	g.fmt = 1;
	RANGE("i8 group lines (32 B)", gxs_lines(g, 5, l), 2, 2);
	RANGE("i8 group lines (128 B)", gxs_lines(g, 7, l), 2, 2);
	//a 638 wide copy + clear clears up to 639 , a 606 wide one from 2 also in the tile right of its pixels
	{
		gxt_copy cp;
		memset(&cp, 0, sizeof(cp));
		cp.clear = true;
		cp.w = 638;
		cp.h = 528;
		uint32_t cn;
		bool wh;
		RANGE("copy + clear 638 : last tile , copied", gxs_copy_px(cp, 19, &cn, &wh), 960, 960);
		RANGE("copy + clear 638 : last tile , cleared whole", wh && cn == 1024, 1, 1);
		RANGE("copy + clear 638 : last tile row", gxs_copy_px(cp, 320, &cn, &wh) == 512 && wh && cn == 512, 1, 1);
		cp.x = 2;
		cp.w = 606;
		RANGE("copy + clear 606 at 2 : cleared , not copied", gxs_copy_px(cp, 19, &cn, &wh) == 0 && !wh && cn == 64, 1, 1);
		cp.clear = false;
		RANGE("copy 606 at 2 : no clear", gxs_copy_px(cp, 18, &cn, &wh) == 1024 && !wh && cn == 0, 1, 1);
	}
	//a quad w/ 2 of its 4 pixels shaded , an indirect fetch (all 4 pixels) , a dependent one (the 2) : 4 + 2 groups ,
	//each texel once . hsr , a later prim over one of the 2 : 4 + 1 , and its own
	{
		gxs_cfg cf;
		gxs_cfg_default(&cf);
		gxs_frame fr;
		fr.clear();
		for (uint32_t i = 0; i < 6; i++)
			fr.taps.push_back(0x1000 + i * 64);
		fr.fetches.push_back({ GXT_F_IND, 1, 15, 1, 0 });
		fr.fetches.push_back({ GXT_F_DEP, 1, 10, 1, 4 });
		fr.quads.push_back({ 4, 6, 10, 10, 0, 2 });
		fr.quads.push_back({ 4, 6, 2, 2, 2, 0 });
		fr.prims.push_back({ 2, 0, 1 });
		fr.prims.push_back({ 2, 1, 1 });
		fr.draws.emplace_back();
		gxs_draw& d = fr.draws[0];
		d.ntev = 1;
		memset(d.tlx, -1, sizeof(d.tlx));
		d.tlx[0] = 0;
		d.tl.push_back({ 0, { 0, 1 } });
		std::vector<gxs_px> px;
		std::vector<gxs_grp> g;
		std::vector<uint32_t> syn;
		double e;
		for (int hsr = 0; hsr < 2; hsr++)
		{
			cf.hsr = hsr;
			d.ovw = hsr != 0;
			gxs_tile_stream(cf, fr, { 0 }, 0, px, g, syn, 0, &e);
			uint32_t t = 0;
			for (const gxs_grp& x : g)
				t += 1u << ((x.taps[0] - 0x1000) / 64 * 4);
			RANGE(hsr ? "indirect groups , hsr" : "indirect groups of the unshaded pixels", t, hsr ? 0x101111 : 0x111111, hsr ? 0x101111 : 0x111111);
			RANGE("  pixels , groups a pixel", px.size() == (hsr ? 2 : 3) && (hsr ? px[1].ng == 5 : px[0].ng == 4 && px[1].ng == 2), 1, 1);
		}
	}
	printf("selftest: %d failures\n", fails);
	if (fails)
		exit(1);
}
