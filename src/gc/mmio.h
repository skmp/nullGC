#pragma once
#include "types.h"

//mmio blocks at 0xCC00xxxx (physical 0x0C00xxxx) , mem.cpp decodes the block and calls
//  u32 <blk>_read(u32 off, u32 sz)  /  void <blk>_write(u32 off, u32 v, u32 sz)
//off is relative to the block , sz is 1/2/4 , v is the bus value as a host integer (be semantics :
//a 32 bit read at off of a 16 bit pair is (reg[off]<<16)|reg[off+2])
//all of it runs on the emulation thread
//blocks w/ 16 bit regs use mmio_rd16/mmio_wr16 , w/ 32 bit regs mmio_rd32/mmio_wr32 ,
//or switch on sz themselves where a wide access means more than its halves

enum mmio_blk
{
	MMIO_CP,//0xCC000000 command processor
	MMIO_PE,//0xCC001000 pixel engine
	MMIO_VI,//0xCC002000 video interface
	MMIO_PI,//0xCC003000 processor interface
	MMIO_MI,//0xCC004000 memory interface
	MMIO_DSP,//0xCC005000 dsp interface (mailboxes , aram , ai dma)
	MMIO_DI,//0xCC006000 dvd interface
	MMIO_SI,//0xCC006400 serial interface
	MMIO_EXI,//0xCC006800 external interface
	MMIO_AI,//0xCC006C00 audio interface
	MMIO_GP,//0xCC008000 gather pipe / pi fifo
	MMIO_NONE,//unmapped
	MMIO_BLK_CNT
};

extern const char* const mmio_blk_name[MMIO_BLK_CNT];

//--trace-mmio : mem.cpp prints every access
extern bool mmio_trace;

//an access to a register the block does not model , logged once per block/offset/direction
void mmio_unknown(u32 blk, u32 off, u32 sz, bool wr, u32 v);

typedef u16 mmio_r16_fn(u32 off);
typedef void mmio_w16_fn(u32 off, u16 v);
typedef u32 mmio_r32_fn(u32 off);
typedef void mmio_w32_fn(u32 off, u32 v);

//16 bit register blocks : r/w get an even off
//32 bit = the pair , hi half at off , lo at off+2 , written hi first
//8 bit reads take a byte lane , 8 bit writes merge into the current value (r is called)
static INLINE u32 mmio_rd16(u32 off, u32 sz, mmio_r16_fn* r)
{
	if (sz == 2)
		return r(off & ~1);
	if (sz == 4)
		return ((u32)r(off & ~3) << 16) | r((off & ~3) + 2);
	u16 v = r(off & ~1);
	return (off & 1) ? (v & 0xFF) : (v >> 8);
}
static INLINE void mmio_wr16(u32 off, u32 v, u32 sz, mmio_r16_fn* r, mmio_w16_fn* w)
{
	if (sz == 2)
		w(off & ~1, (u16)v);
	else if (sz == 4)
	{
		w(off & ~3, (u16)(v >> 16));
		w((off & ~3) + 2, (u16)v);
	}
	else
	{
		u32 sh = (off & 1) ? 0 : 8;
		u16 o = r(off & ~1);
		w(off & ~1, (u16)((o & ~(0xFF << sh)) | ((v & 0xFF) << sh)));
	}
}

//32 bit register blocks : r/w get off aligned to 4
//8/16 bit reads take a lane , 8/16 bit writes merge into the current value (r is called)
static INLINE u32 mmio_rd32(u32 off, u32 sz, mmio_r32_fn* r)
{
	u32 v = r(off & ~3);
	if (sz == 4)
		return v;
	if (sz == 2)
		return (off & 2) ? (v & 0xFFFF) : (v >> 16);
	return (v >> ((3 - (off & 3)) * 8)) & 0xFF;
}
static INLINE void mmio_wr32(u32 off, u32 v, u32 sz, mmio_r32_fn* r, mmio_w32_fn* w)
{
	if (sz == 4)
	{
		w(off & ~3, v);
		return;
	}
	u32 sh = (sz == 2) ? ((off & 2) ? 0 : 16) : (3 - (off & 3)) * 8;
	u32 m = (sz == 2 ? 0xFFFFu : 0xFFu) << sh;
	w(off & ~3, (r(off & ~3) & ~m) | ((v << sh) & m));
}
