#pragma once
#include "gxs.h"
#include "gxs_mem.h"

//set associative lru cache of line addresses (tags only)
struct gxs_cache
{
	int sets, ways;
	std::vector<uint32_t> tag;//line + 1 , 0 : empty
	std::vector<uint64_t> age;
	uint64_t clk;
	void init(int bytes, int line, int ways);
	void flush();
	bool has(uint32_t line) const;
	void touch(uint32_t line);
	void fill(uint32_t line);
	void inval_range(uint32_t l0, uint32_t l1);//[l0 , l1)
};

//the tsp's view of a tile : pixels in shading order , each w/ its texture groups (one per fetch)
struct gxs_grp
{
	const uint32_t* taps;//0 while built : synthetic , at syn[so]
	uint32_t so, n, fmt, flags;
};
struct gxs_px
{
	double avail;//the isp has produced it
	uint32_t g0, ng, cost;//groups , front clocks
};

//one model instance : a config , its memories , texture unit and frame buffer state , run over frames
struct gxs_sim
{
	gxs_cfg c;
	gxs_mem m[2];//0 ddr3 , 1 sdram
	gxs_cache tc;
	gxs_stat s;
	int lsh;//log2 line
	//frame buffer tile state : 0 in memory , 1 cleared (constant , not in memory)
	uint8_t tstate[340];
	uint32_t st_pend[340][2];//bytes of the last store not read yet (oracle)
	bool inval_pend;
	uint32_t slot[16];//the state store (COMMANDS.md STATE_SLOTS) : trace state ids , lru
	uint64_t slot_use[16], slot_clk;
	double t;//engine clock
	std::vector<uint32_t> syn;//synthetic indirect taps

	void init(const gxs_cfg& cfg);
	void frame(const gxs_frame& fr);
};

//texel line addresses of a group (deduplicated) , returns the count (<= 16)
uint32_t gxs_lines(const gxs_grp& g, int lsh, uint32_t* out);
//the tile's pixels in tsp order for a config (hsr batches , synthetic indirect) , isp clocks per pixel
void gxs_tile_stream(const gxs_cfg& c, const gxs_frame& fr, const std::vector<uint32_t>& draws, uint32_t tile,
                     std::vector<gxs_px>& px, std::vector<gxs_grp>& g, std::vector<uint32_t>& syn, double isp0, double* isp_end);
//efb copy destination bytes per source pixel
double gxs_copy_bpp(const gxt_copy& cp);
//a copy's source pixels in a tile , *clr : the ones it clears (the width rounded up to 4) , *whole : the whole tile
uint32_t gxs_copy_px(const gxt_copy& cp, uint32_t tile, uint32_t* clr, bool* whole);
//tiles of a window in the config's order
void gxs_tile_order(int order, const bool* touched, std::vector<uint32_t>& out);
