#pragma once
#include "types.h"

//pe bounding box (measured on a wii , docs/hw/GX_PIXEL.md) : BP_BBOX0 = left | right << 10 , BP_BBOX1 = top |
//bottom << 10 (10 bit fields) , read back at pe 0x10 left , 0x12 right , 0x14 top , 0x16 bottom . every pixel a draw
//counts widens it , in efb coordinates , rounded out to its 2x2 quad : left = min(left , x & ~1) , right =
//max(right , x | 1) , top / bottom the same in y . no reset between draws ; a box w/ left > right (the 0x3FF / 0
//reset) reads back as written until a pixel widens it
//counted : covered pixels (inside the scissor) . BP_PE_CTRL bit 6 (early z) set : all of them , whatever the z
//test and the alpha test do (also w/ z off) ; clear : those passing the alpha test and the z test . the field
//mask and the color / alpha update don't matter
//gp reset (pi fifo reset) : left / top 0x3FE , right / bottom 0 . power on : the same (*)

#define GX_BB_EMPTY 0x7FFFFFFF

//pixels counted , not yet in the box
struct gx_bb_acc
{
	s32 l, r, t, b;
	void clear()
	{
		l = t = GX_BB_EMPTY;
		r = b = -1;
	}
	bool empty() const
	{
		return r < 0;
	}
	//pixels [xl , xr] x [yt , yb]
	void add(s32 xl, s32 xr, s32 yt, s32 yb)
	{
		xl &= ~1;
		yt &= ~1;
		xr |= 1;
		yb |= 1;
		l = xl < l ? xl : l;
		r = xr > r ? xr : r;
		t = yt < t ? yt : t;
		b = yb > b ? yb : b;
	}
};

//box : l r t b (10 bits each) . merge is atomic (the sw raster threads)
void gx_bbox_merge(u32 box[4], const gx_bb_acc* a);
//the pe 0x10-0x16 words
void gx_bbox_out(const u32 box[4], u16 v[4]);

//BP_BBOX0/1 (gx_cp.cpp , the queued triangles drawn first)
void gx_bbox_bp(u32 reg, u32 v);
//pe 0x10 + 2i , syncs
u16 gx_bbox_read(u32 i);
//gp reset , the gx side parked
void gx_bbox_gp_reset();
