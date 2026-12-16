#pragma once
#include <stdint.h>
#include <stdio.h>
#include "gc/gx/sw/sw_trace_fmt.h"

//sw renderer trace reader (--gx-trace , docs/fpga/TRACE.md) : records in file order + decoders for the
//record payloads . plain c++ , no emulator code : the fpga study / models link it alone (include path : src/)

struct gxt_file
{
	FILE* f;
	uint32_t version, efb_w, efb_h, tile;
	uint32_t* w;//the current record's payload
	uint32_t cap;
	bool err;//bad header , truncated record
};

struct gxt_rec
{
	uint32_t type, n;//GXT_* , payload words
	const uint32_t* w;//valid until the next gxt_next
};

bool gxt_open(gxt_file* t, const char* path);
//false at the end of the file (t->err : it ended inside a record)
bool gxt_next(gxt_file* t, gxt_rec* r);
void gxt_close(gxt_file* t);

//GXT_STATE
struct gxt_slot
{
	uint32_t idx;//tev stage , or ind stage when ind
	bool ind, dep;
	uint32_t map, coord, bt;
};
struct gxt_map
{
	uint32_t fmt;
	bool ok, tmem;
	uint32_t nlev, w, h;
	uint32_t a, b;//ram address , or tmem even / odd
	uint32_t tlut;//ci : tmem byte address | format << 20
	uint32_t mode0, mode1;//BP_TX_MODE0/1
};
struct gxt_state
{
	uint32_t id, seq;
	//raw bp
	uint32_t genmode, pe_ctrl, zmode, blend, const_alpha, alpha_test, ztex1, field_mask, fog, sc_tl, sc_br, sc_ofs;
	uint32_t flags;//GXT_S_*
	uint32_t zfunc, fmt, ntev, nind;
	uint32_t nslot;
	gxt_slot slot[20];
	uint32_t maps;//bit m : map m used , map[m] valid
	gxt_map map[8];
};
bool gxt_state_dec(const gxt_rec* r, gxt_state* s);
//overwrite only : z test + update , z before texturing , no alpha kill / z texture , no blend / logic /
//subtract , color written : the polly2 style batch (visible pixel per batch first , then shade)
bool gxt_state_overwrite(const gxt_state* s);

//GXT_DRAW
struct gxt_draw
{
	uint32_t id, state, ntri;
};
//GXT_TILE
struct gxt_tile
{
	uint32_t idx, x, y;//tile index , its top left efb pixel
	uint32_t nprim, batch;
};
//GXT_PRIM
struct gxt_prim
{
	uint32_t id;
	int32_t x0, y0, x1, y1;//bbox inside the tile , x0 > x1 : empty
	uint32_t area;
};
//GXT_QUAD : pixel masks (bit i : pixel (x + (i & 1) , y + (i >> 1)))
struct gxt_quad
{
	uint32_t x, y;
	uint32_t cov;//rasterized
	uint32_t field;//after the field mask
	uint32_t shaded;//after early z : the pixels textured (0 : the tev did not run)
	uint32_t tev;//after the alpha test
	uint32_t written;//after late z , written to the efb
	uint32_t nfetch;//GXT_FETCH records that follow
};
//GXT_FETCH
struct gxt_fetch
{
	uint32_t slot, map, mask, l0, flags, fmt;
	uint32_t per;//taps per pixel : (lin ? 4 : 1) * (tri ? 2 : 1)
	uint32_t n;//taps
	const uint32_t* a;//byte addresses , per pixel in mask : level l0 taps then l0 + 1 ones
};
//GXT_COPY
struct gxt_copy
{
	uint32_t frame;//xfb copies before this one
	uint32_t ctrl;//BP_COPY
	bool xfb, clear;
	uint32_t x, y, w, h;//efb source rect
	uint32_t dst, stride;//bytes
	uint32_t clear_ar, clear_gb, clear_z;
	uint32_t pe_ctrl, zmode, blend;
};
//GXT_PRELOAD
struct gxt_preload
{
	uint32_t ram, even, odd, count, type, bytes;
};
//GXT_TLUT
struct gxt_tlut
{
	uint32_t ram, tmem, bytes;
};
//GXT_EFB
struct gxt_efb
{
	uint32_t x, y;
	bool z, write;
	uint32_t v;
};
//GXT_END
struct gxt_end
{
	uint32_t cnt[GXT_NTYPES];//records per type (GXT_PE : 0 in traces w/o it)
	uint64_t taps;
};

//false : the payload is too short / inconsistent
bool gxt_draw_dec(const gxt_rec* r, gxt_draw* d);
bool gxt_tile_dec(const gxt_rec* r, uint32_t efb_w, uint32_t tile, gxt_tile* t);
bool gxt_prim_dec(const gxt_rec* r, gxt_prim* p);
bool gxt_quad_dec(const gxt_rec* r, gxt_quad* q);
bool gxt_fetch_dec(const gxt_rec* r, gxt_fetch* f);
bool gxt_copy_dec(const gxt_rec* r, gxt_copy* c);
bool gxt_preload_dec(const gxt_rec* r, gxt_preload* p);
bool gxt_tlut_dec(const gxt_rec* r, gxt_tlut* t);
bool gxt_efb_dec(const gxt_rec* r, gxt_efb* e);
bool gxt_end_dec(const gxt_rec* r, gxt_end* e);

//texture formats : block bytes (rgba8 64 : a r 32 then g b 32) , block size log2 , bits per texel
uint32_t gxt_blk_bytes(uint32_t fmt);
uint32_t gxt_blk_wl(uint32_t fmt);
uint32_t gxt_blk_hl(uint32_t fmt);
const char* gxt_fmt_name(uint32_t fmt);
const char* gxt_type_name(uint32_t type);
