//memory models (gxs_mem.h)
#include "gxs_mem.h"
#include <math.h>

void gxs_mem::init_ddr3(double clk, double lat_ns, double spread_ns, double tail_p, double tail_ns, int out, double others)
{
	kind = 0;
	d_lat = lat_ns * clk / 1000;
	d_spread = spread_ns * clk / 1000;
	d_tail_p = tail_p;
	d_tail = tail_ns * clk / 1000;
	d_out = out < 1 ? 1 : out;
	d_busy = others < 0 ? 0 : others;
	if (d_busy > 0.9)
		d_busy = 0.9;
	reset_state();
}

//as4c16m16sa-6 / w9825g6kh-6 (docs/fpga/BOARD.md 5.2) , cl2 up to 100 MHz
void gxs_mem::init_sdram(double clk, double sd_clk, int ovh)
{
	kind = 1;
	s_ratio = sd_clk / clk;
	double ns = 1000 / sd_clk;
	s_cl = sd_clk <= 100 ? 2 : 3;
	s_rcd = (int)ceil(18 / ns - 1e-9);
	s_rp = (int)ceil(18 / ns - 1e-9);
	s_ras = (int)ceil(42 / ns - 1e-9);
	s_rrd = (int)ceil(12 / ns - 1e-9);
	s_wr = (int)ceil(12 / ns - 1e-9);
	s_rfc = (int)ceil(60 / ns - 1e-9);
	s_refi = (int)(7800 / ns);
	s_ovh = ovh;
	reset_state();
}

void gxs_mem::reset_state()
{
	q[0].clear();
	q[1].clear();
	while (!fly.empty())
		fly.pop();
	rd_fly.clear();
	cmd_free = last_done = bus_free = 0;
	for (int i = 0; i < 4; i++)
	{
		open[i] = -1;
		act_t[i] = -1e9;
		wr_end[i] = -1e9;
		rd_end[i] = -1e9;
	}
	last_act = -1e9;
	next_ref = kind == 1 ? s_refi : 0;
	last_wr = false;
	rng = 0x9E3779B97F4A7C15ull;
	busy = 0;
	rd_b = wr_b = 0;
}

double gxs_mem::rnd()
{
	rng ^= rng << 13;
	rng ^= rng >> 7;
	rng ^= rng << 17;
	return (double)(rng >> 11) * (1.0 / 9007199254740992.0);
}

void gxs_mem::enq(int prio, uint32_t addr, uint32_t bytes, bool wr, uint32_t tag, double t)
{
	q[prio].push_back({ addr, bytes, wr, tag, t });
}

//when the request can start (no side effects)
static double start_of(const gxs_mem* m, const gxs_mreq& r)
{
	double s = r.t > m->cmd_free ? r.t : m->cmd_free;
	if (m->kind == 0 && !r.wr)
	{
		size_t n = m->rd_fly.size();
		//in order completions : the ones still in flight at s are a suffix
		size_t lo = 0;
		while (lo < n && m->rd_fly[lo] <= s)
			lo++;
		if (n - lo >= (size_t)m->d_out)
			s = m->rd_fly[n - m->d_out];
	}
	return s;
}

double gxs_mem::sched_ddr3(const gxs_mreq& r, double s)
{
	double st = 1 / (1 - d_busy);
	double beats = ceil(r.bytes / 8.0) * st;
	busy += beats;
	if (r.wr)
	{
		cmd_free = s + beats;
		wr_b += r.bytes;
		return s + beats;
	}
	rd_b += r.bytes;
	while (!rd_fly.empty() && rd_fly.front() <= s)
		rd_fly.erase(rd_fly.begin());
	double lat = d_lat + d_spread * rnd();
	if (d_tail_p > 0 && rnd() < d_tail_p)
		lat += d_tail;
	lat *= 1 + d_busy;
	double done = s + lat + beats;
	if (done < last_done + beats)
		done = last_done + beats;
	last_done = done;
	rd_fly.push_back(done);
	cmd_free = s + 1;
	return done;
}

double gxs_mem::sched_sdram(const gxs_mreq& r, double s)
{
	double t0 = s * s_ratio + s_ovh;
	if (t0 < cmd_free * s_ratio)
		t0 = cmd_free * s_ratio;
	//refresh : precharge all , tRFC
	while (t0 >= next_ref)
	{
		double tr = next_ref > bus_free ? next_ref : bus_free;
		for (int b = 0; b < 4; b++)
		{
			if (wr_end[b] + s_wr > tr)
				tr = wr_end[b] + s_wr;
			if (open[b] >= 0 && act_t[b] + s_ras > tr)
				tr = act_t[b] + s_ras;
			open[b] = -1;
		}
		double after = tr + s_rp + s_rfc;
		busy += (s_rp + s_rfc) / s_ratio;//the bus can't be used
		if (bus_free < after)
			bus_free = after;
		if (t0 < after)
			t0 = after;
		next_ref += s_refi;
	}
	int b = (r.addr >> 10) & 3, row = (int)(r.addr >> 12);
	double tc = t0;
	if (open[b] != row)
	{
		double ta = t0;
		if (open[b] >= 0)
		{
			double tp = t0;
			if (act_t[b] + s_ras > tp)
				tp = act_t[b] + s_ras;
			if (wr_end[b] + s_wr > tp)
				tp = wr_end[b] + s_wr;
			//a read's precharge : at the earliest cl - 1 clocks before its last beat
			if (rd_end[b] - s_cl + 1 > tp)
				tp = rd_end[b] - s_cl + 1;
			ta = tp + s_rp;
		}
		if (ta < last_act + s_rrd)
			ta = last_act + s_rrd;
		act_t[b] = ta;
		last_act = ta;
		open[b] = row;
		tc = ta + s_rcd;
	}
	double beats = ceil(r.bytes / 2.0);
	double ds;
	if (!r.wr)
		ds = tc + s_cl > bus_free + (last_wr ? 1 : 0) ? tc + s_cl : bus_free + (last_wr ? 1 : 0);
	else
		ds = tc > bus_free + (last_wr ? 0 : s_cl + 1) ? tc : bus_free + (last_wr ? 0 : s_cl + 1);
	double de = ds + beats;
	bus_free = de;
	(r.wr ? wr_end[b] : rd_end[b]) = de;
	last_wr = r.wr;
	busy += beats / s_ratio;
	(r.wr ? wr_b : rd_b) += r.bytes;
	//the next command : one after this one's
	cmd_free = (ds - (r.wr ? 0 : s_cl) + 1) / s_ratio;
	return de / s_ratio + 2;//+ the clock crossing back
}

void gxs_mem::advance(double t)
{
	for (;;)
	{
		int p = -1;
		double s = 0;
		for (int i = 0; i < 2 && p < 0; i++)
		{
			if (q[i].empty())
				continue;
			double si = start_of(this, q[i].front());
			if (si <= t)
			{
				p = i;
				s = si;
			}
		}
		if (p < 0)
			return;
		gxs_mreq r = q[p].front();
		q[p].pop_front();
		double d = kind == 0 ? sched_ddr3(r, s) : sched_sdram(r, s);
		fly.push({ d, r.tag });
	}
}

double gxs_mem::next_event() const
{
	double n = 1e300;
	if (!fly.empty())
		n = fly.top().t;
	for (int i = 0; i < 2; i++)
	{
		if (!q[i].empty())
		{
			double s = start_of(this, q[i].front());
			if (s < n)
				n = s;
		}
	}
	return n;
}

bool gxs_mem::done(double t, uint32_t* tag)
{
	if (fly.empty() || fly.top().t > t)
		return false;
	*tag = fly.top().tag;
	fly.pop();
	return true;
}
