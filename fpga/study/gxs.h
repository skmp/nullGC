#pragma once
#include <stdint.h>
#include <vector>
#include "gxt_read.h"

//gx_study : replays sw renderer traces (--gx-trace) through a parameterised model of a tile engine's texture
//and frame buffer memory traffic (docs/fpga/TEXTURE_STUDY.md) . cycle approximate , not bit exact

//---- one frame of the trace (records up to and incl. an xfb copy) , config independent
struct gxs_fetch
{
	uint32_t flags, fmt, mask, per;
	uint32_t tap0;//index into gxs_frame.taps
};
struct gxs_quad
{
	uint32_t x, y;//tile local , even
	uint32_t shaded, written;//pixel masks
	uint32_t f0, nf;//fetches
};
struct gxs_prim
{
	uint32_t rows;//bbox rows inside the tile (0 : empty)
	uint32_t q0, nq;//quads
};
struct gxs_tl//a draw's prims in one tile
{
	uint32_t tile;
	std::vector<uint32_t> prims;
};
struct gxs_draw
{
	uint32_t flags;//GXT_S_*
	uint32_t ntev, zfunc;
	uint32_t state;//trace state id
	uint32_t prim_b;//command stream bytes of a prim record w/ its attributes (COMMANDS.md : 21 words + 12 a colour + 18 a texcoord)
	bool ovw;//overwrite only (gxt_state_overwrite)
	std::vector<gxs_tl> tl;
	int tlx[340];//tile -> index into tl , -1
};
enum
{
	GXS_DRAW,
	GXS_SYNC,
	GXS_INVAL,
	GXS_COPY,
	GXS_EFB,
	GXS_RESET,
	GXS_LOAD,//preload / tlut : bytes read from ram
};
struct gxs_op
{
	uint32_t kind, i;//GXS_* , draw / copy index , bytes for GXS_LOAD , GXS_SY_* for GXS_SYNC
};
//GXS_SYNC : the raise (GXT_PE_FINISH , _TOKEN , _TOKEN_INT , 3 unknown) | observed : the cpu read PE_ISR /
//PE_TOKEN or wrote PE_ISR before the next sync
#define GXS_SY_KIND 3
#define GXS_SY_OBS 4
struct gxs_frame
{
	std::vector<gxs_op> ops;
	std::vector<gxs_draw> draws;
	std::vector<gxt_copy> copies;
	std::vector<gxs_prim> prims;
	std::vector<gxs_quad> quads;
	std::vector<gxs_fetch> fetches;
	std::vector<uint32_t> taps;
	bool xfb;//ends w/ an xfb copy (a whole frame)
	void clear();
};
struct gxs_reader
{
	gxt_file f;
	std::vector<gxt_state> states;//by id - 1
	uint32_t cur_state;
	bool eof;
};
bool gxs_open(gxs_reader* r, const char* path);
//false : no more records
bool gxs_frame_read(gxs_reader* r, gxs_frame* fr);

//---- model parameters
struct gxs_cfg
{
	char name[64];
	double clk;//engine MHz
	//placement : 0 ddr3 (f2sdram 64 bit) , 1 sdram (16 bit)
	int tex_mem, fb_mem;
	//sdram
	double sd_clk;//MHz
	int sd_ovh;//controller sdram clocks added to every access
	//ddr3
	double dd_lat, dd_spread, dd_tail_p, dd_tail;//ns : base + uniform spread , tail_p of them + tail
	int dd_out;//outstanding reads
	double dd_busy;//port share taken by others (0 .. 0.9)
	//cache
	int c_kb, c_line, c_ways;
	//queue
	int q_depth, q_look, q_probe, q_pf, q_dem, q_hits;
	int q_hum;//hit under miss : serve any ready entry within the queue (results reordered back)
	int q_walk;//the walker runs all the time (polly2 : only while the head waits)
	int q_ideal;//every access hits (no memory)
	int dep_lat;//clocks from an indirect texel to its dependent fetch's address
	int dep_ign;//dependent fetches issue as if their address were known (the penalty's reference)
	//tsp / isp
	int tsp_rate, tev_clk, isp_setup;
	int hsr, batch;//overwrite only draws : visible pixel per batch of <= batch prims first
	int order;//tile order : 0 row major , 1 serpentine , 2 z order
	int synth_ind;//every textured pixel gets an indirect fetch , its fetches become dependent
	//frame buffer
	int fb_bpp;//bytes per pixel , colour and z each
	int fb_skip_clear;//cleared tiles are not loaded
	int fb_cover;//no load when the window's first draw on the tile overwrites it all
	int fb_fuse;//a copy at the window end reads the tile buffer (copy + clear : no store)
	int fb_dirty;//store only the 32 byte chunks written (tiles in memory state)
	int fb_ideal;//no frame buffer or copy traffic (texturing alone)
	//window barriers
	int b_sync;//syncs end windows : 0 none (lazy , a bound) , 1 all (v0.1 , blocking fences) , 2 those the cpu observes
	int b_inval;
	//the command stream : tile lists , prim records and states read from ddr3 per tile visit (off w/ fb_ideal)
	int cmd, st_slots;
};
void gxs_cfg_default(gxs_cfg* c);
//"key=value,key=value" , false : unknown key
bool gxs_cfg_set(gxs_cfg* c, const char* kv);

//---- statistics (per run , summed over frames)
struct gxs_stat
{
	uint64_t frames;
	double cyc;//engine clocks
	double c_tsp_stall;//the queue head waits for memory (texels)
	double c_dep;//... for a dependent fetch's address
	double c_front;//the front can't push : queue full
	double c_fb;//no tile buffer : waiting for a load / store
	double c_isp;//the tsp waits for the isp
	double c_copy;//waiting for copies at barriers
	uint64_t px, grp, grp_dep, lines, miss, pf, pf_used, flushes;//miss : line fills issued
	uint64_t windows, tile_visits;
	//bytes by memory and use
	uint64_t dd_tex, sd_tex, dd_fb_rd, dd_fb_wr, sd_fb_rd, sd_fb_wr, dd_copy_wr, fb_copy_rd;
	uint64_t fb_ld_c, fb_ld_z, fb_st_c, fb_st_z;//fb bytes by plane (any memory)
	uint64_t fb_st_c_used, fb_st_z_used;//stores whose data was read later (oracle)
	double dd_busy, sd_busy;//data bus clocks (engine clocks)
	uint64_t pre_b;//preload / tlut bytes
	uint64_t dd_list, dd_prim, dd_state;//command stream bytes (ddr3)
	uint64_t syncs, syncs_obs, syncs_k[4];//syncs (GXS_SY_KIND) , observed
};

void gxs_selftest();//exits on failure
