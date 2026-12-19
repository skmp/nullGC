#pragma once
#include "types.h"

//trace driven cache models for the fpga r0 sizing (--gx-profile , prf.cpp) , no emulator state in here (unit tested)
//
//pc_cache : set associative , lru , a line is a key (u64) w/ per pixel valid/dirty bits (mw words of 64 , 0 : none)
//pc_efb : the efb tile cache . color and z are separate lines of tile x tile pixels (key tile * 2 + plane , in
//  neighbouring sets) , 4 bytes a pixel in ddr3 . a
//  line is fetched whole , written back as the 32 byte bursts (8 pixels of a row) that have a dirty pixel (byte
//  masked , so a line that was never fetched writes back only what it wrote)
//  fclr : per tile clear flags (on chip) , a clear covering a whole tile sets the flag and drops the line w/o a write
//    back , a miss on a flagged tile takes the clear value (no fetch , the line dirty) ; else clears write through .
//    a clear w/ a channel masked (part) flags a tile that isn't here 2 : a miss makes the line dirty (byte masked) ,
//    not valid (a read fetches it) , an efb copy reads it from ddr3 ; on a line here it's byte masked writes (pw)
//  nofetch : a write miss w/o a read allocates w/o a fetch ; a later read of a pixel it doesn't have fetches the line
//  partial writes (pw : a masked channel , byte enables at 4 bytes a pixel) make a pixel dirty , not valid
//  flush : the end of a segment of a binning engine (every line written back and dropped , zdead : z w/o a write back)
//pc_tex : the texture l1 , 32 byte lines (one gx block) of guest ram , invalidated whole
struct pc_cache
{
	u32 sets, ways, mw;
	u64* tag;//sets * ways , ~0 : empty
	u64* age;//lru stamp
	u64* valid;//mw words a line
	u64* dirty;
	u64 clk;
};
bool pc_init(pc_cache* c, u32 lines, u32 ways, u32 mw);
void pc_free(pc_cache* c);
void pc_clear(pc_cache* c);
//line index of key , -1 : not there (no lru change)
s32 pc_find(const pc_cache* c, u64 key);
//key's line , found or allocated (lru) , *hit , the victim's tag (~0 : none) / dirty words go to vt / vd (mw words)
u32 pc_get(pc_cache* c, u64 key, bool* hit, u64* vt, u64* vd);

struct pc_efb_cfg
{
	u32 tile;//8 16 32 (only)
	u32 kb;//cache size
	u32 ways;
	bool fclr, nofetch;
};
struct pc_stat
{
	u64 acc, miss;
	u64 fill, wb, crd;//ddr3 bytes : line fills , write backs , efb copy reads (not cached)
};
struct pc_efb
{
	pc_efb_cfg c;
	pc_cache k;
	u32 tx, ty;//tiles across , down
	u8* flag;//[plane][tile] clear pending : 1 , 2 w/ a channel masked
	pc_stat s;
};
#define PC_EFB_W 640
#define PC_EFB_H 528
bool pc_efb_init(pc_efb* e, const pc_efb_cfg* c);
void pc_efb_free(pc_efb* e);
//a 2x2 quad at x y (even) of plane (0 color , 1 z) : rd / wr / pw (partly written) pixel masks (bit i : x + (i & 1) ,
//y + (i >> 1))
void pc_efb_quad(pc_efb* e, u32 plane, u32 x, u32 y, u32 rd, u32 wr, u32 pw);
//words [w0 , w0 + n) of tile's line in plane : pixels read rd , written wr , partly written pw (0 : none) (a write
//before a read of the same pixel , rd shouldn't have the pixels wr has)
void pc_efb_acc(pc_efb* e, u32 plane, u32 tile, u32 w0, u32 n, const u64* rd, const u64* wr, const u64* pw);
void pc_efb_flush(pc_efb* e, bool zdead);
//clear of the rect [x0 , x1] x [y0 , y1] in plane , part : some channels masked (byte masked writes , no fast clear)
void pc_efb_clear(pc_efb* e, u32 plane, u32 x0, u32 y0, u32 x1, u32 y1, bool part);
//efb copy source read of the rect : lines there serve it (a partly valid one is fetched) , else ddr3 bursts
//(cleared tiles : none) , nothing allocated
void pc_efb_copy(pc_efb* e, u32 plane, u32 x0, u32 y0, u32 x1, u32 y1);

//coalesced efb accesses (the profiler's speed) : the quads on one 32x32 region in a row (a triangle's , or the next
//ones') merged per line , a pixel read only when nothing before it in the run wrote it , then replayed into every
//model of that tile size in first touch order . the bytes are the same as quad by quad , a line's partial fetch
//isn't counted as a miss of its own
#define PC_EQ_N 32
struct pc_eq_ent
{
	u32 plane, tile, w0, w1;
	u64 rd[16], wr[16], pw[16];
};
struct pc_eq
{
	u32 tile;
	s32 bin;
	u32 n;
	pc_eq_ent k[PC_EQ_N];
};
void pc_eq_init(pc_eq* q, u32 tile);
//e : ne models of q's tile size , replayed into when the quad is in another 32x32 region (or the queue is full)
void pc_eq_quad(pc_eq* q, pc_efb* e, u32 ne, u32 plane, u32 x, u32 y, u32 rd, u32 wr, u32 pw);
void pc_eq_flush(pc_eq* q, pc_efb* e, u32 ne);

struct pc_tex
{
	u32 kb, ways;
	pc_cache k;
	pc_stat s;
};
bool pc_tex_init(pc_tex* t, u32 kb, u32 ways);
void pc_tex_free(pc_tex* t);
//a 32 byte line (guest ram byte address >> 5)
void pc_tex_acc(pc_tex* t, u32 line);
void pc_tex_inval(pc_tex* t);
