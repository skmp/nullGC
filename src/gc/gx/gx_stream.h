#pragma once
#include "types.h"
#include "gc/mem/gmem.h"

//reader over guest byte order command/vertex data , in place in ram or in a bounce buffer laid out like ram
//(byte reversed on le hosts , forward on be) , so every field is one native load , no swaps
//the reader does no bounds checks : the cp only hands out windows that hold the bytes asked for
struct gx_stream
{
	u8* p;
#if HOST_BIG_ENDIAN
	//lo : lowest host address of a run of n guest bytes laid out like ram
	void init_host(u8* lo, u32 n)
	{
		p = lo;
	}
	u8* next(u32 n)
	{
		u8* rv = p;
		p += n;
		return rv;
	}
#else
	void init_host(u8* lo, u32 n)
	{
		p = lo + n;
	}
	u8* next(u32 n)
	{
		p -= n;
		return p;
	}
#endif
	//guest ram [pa , pa+n) , pa+n <= RAM_SIZE
	void init_ram(u32 pa, u32 n)
	{
		init_host(gptr(pa, n), n);
	}
	u8 r8()
	{
		return *next(1);
	}
	u16 r16()
	{
		u16 v;
		memcpy(&v, next(2), 2);
		return v;
	}
	u32 r32()
	{
		u32 v;
		memcpy(&v, next(4), 4);
		return v;
	}
	f32 rf32()
	{
		f32 v;
		memcpy(&v, next(4), 4);
		return v;
	}
	void skip(u32 n)
	{
		next(n);
	}
};
