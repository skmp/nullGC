#pragma once
#include "types.h"

//gekko locked cache scratchpad , 16k at ea 0xE0000000 when hid2[lce]
//(half of the l1 dcache locked , the sdk calls it the l2/locked cache)
//stored like ram (byte reversed on le) so dma is a memcpy per line
//the 64k window at 0xE000xxxx mirrors the 16k , with lce=0 reads are 0 and writes drop

#define L2C_BASE 0xE0000000
#define L2C_SIZE 0x4000
#define L2C_MASK (L2C_SIZE - 1)

static INLINE bool l2c_window(u32 ea)
{
	return (ea >> 16) == (L2C_BASE >> 16);
}

//mem.cpp , reset/map the 0xE000 slow path handler
void l2c_reset();
void l2c_map();

//lce on ?
bool l2c_enabled();
//dcbz_l , zero the 32 byte line of ea (window offset)
void l2c_zero_line(u32 ea);
//dma per dmau/dmal (dmal_t set) , done at once (the caller clears t/f)
void l2c_dma(u32 dmau, u32 dmal);

//be word at window offset , any alignment , wraps
u32 l2c_r32(u32 ofs);
void l2c_w32(u32 ofs, u32 v);
