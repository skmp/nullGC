#pragma once
#include <stdint.h>
#include <deque>
#include <queue>
#include <vector>

//memory models , times in engine clocks (double) . one controller , two request queues (0 : texture fills ,
//high priority ; 1 : frame buffer / copy transfers , low) , not preemptive . requests complete through done()
//
//ddr3 : the f2sdram 64 bit port at the engine clock . read latency = base + uniform spread (+ a tail for some) ,
//  beats at 1 a clock , reads return in order , up to `out` reads in flight . writes are posted , they hold the
//  command port for their beats . `busy` : the share of the port others (cpu , scaler) take , it stretches beats
//  and latency
//sdram : 16 bit , 4 banks , 1 KB rows (as4c16m16sa / w9825g6kh) , open row policy , one command a clock ,
//  bank activates overlap other banks' data (an idealised controller) , read/write turnaround , refresh every
//  tREFI (all rows closed) . bank = addr bits 10-11 , row = addr >> 12
struct gxs_mreq
{
	uint32_t addr, bytes;
	bool wr;
	uint32_t tag;//the client's
	double t;//enqueued
};
struct gxs_mdone
{
	double t;
	uint32_t tag;
	bool operator<(const gxs_mdone& o) const
	{
		return t > o.t;//min heap
	}
};

struct gxs_mem
{
	int kind;//0 ddr3 , 1 sdram
	//ddr3
	double d_lat, d_spread, d_tail_p, d_tail, d_busy;
	int d_out;
	//sdram , in sdram clocks
	double s_ratio;//sdram clocks per engine clock
	int s_cl, s_rcd, s_rp, s_ras, s_rrd, s_wr, s_rfc, s_refi, s_ovh;
	//state
	std::deque<gxs_mreq> q[2];
	std::priority_queue<gxs_mdone> fly;//scheduled , not yet reported
	std::vector<double> rd_fly;//ddr3 : read completions in flight (in order)
	double cmd_free, last_done, bus_free;
	int open[4];
	double act_t[4], wr_end[4], rd_end[4], last_act, next_ref;
	bool last_wr;
	uint64_t rng;
	double busy;//data bus clocks (engine clocks)
	uint64_t rd_b, wr_b;

	void init_ddr3(double clk, double lat_ns, double spread_ns, double tail_p, double tail_ns, int out, double others);
	void init_sdram(double clk, double sd_clk, int ovh);
	void reset_state();
	void enq(int prio, uint32_t addr, uint32_t bytes, bool wr, uint32_t tag, double t);
	//schedule what can start by t
	void advance(double t);
	//next time something can happen (start or complete) , 1e300 : idle
	double next_event() const;
	//pop one completion <= t
	bool done(double t, uint32_t* tag);
	bool idle() const
	{
		return q[0].empty() && q[1].empty() && fly.empty();
	}
private:
	double rnd();
	double sched_ddr3(const gxs_mreq& r, double t0);
	double sched_sdram(const gxs_mreq& r, double t0);
};
