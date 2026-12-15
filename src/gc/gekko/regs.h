#pragma once
#include "types.h"
#include "gc/gc_context.h"
#include "bits.h"
#include "spr.h"

//cpu state lives in gc_context (gc/gc_context.h) , these keep the old names
#define gpr (gc_ctx()->gpr)
#define fpr (gc_ctx()->fpr)
#define cnt (gc_ctx()->cnt)
#define fpscr (gc_ctx()->fpscr)
#define pc (gc_ctx()->pc)
#define npc (gc_ctx()->npc)
#define msr (gc_ctx()->msr)
#define cr (gc_ctx()->cr)
#define xer (gc_ctx()->xer)

void set_cr(u32 nv);
u32 get_cr();

void set_xer(u32 nv);
u32 get_xer();

//cr is 32 bytes , one per bit , in bit order
#define cr_bit(x) (((u8*)cr)[x])

//cr field (4 bytes , 0/1) <-> nibble (lt gt eq so , lt = bit 3) , one multiply instead of 4 shifts/ors
//the field as one host word : le lt|gt<<8|eq<<16|so<<24 , be lt<<24|gt<<16|eq<<8|so (the dynarec does the same)
static INLINE u32 cr_pack(u32 w)
{
#if HOST_BIG_ENDIAN
	return ((w * 0x01020408u) >> 24) & 0xF;
#else
	return ((w * 0x08040201u) >> 24) & 0xF;
#endif
}
static INLINE u32 cr_unpack(u32 nib)
{
#if HOST_BIG_ENDIAN
	return ((nib & 0xF) * 0x00204081u) & 0x01010101u;
#else
	return (((nib & 0xF) * 0x08040201u) >> 3) & 0x01010101u;
#endif
}
static INLINE u32 cr_field_word(u32 f)
{
	u32 w;
	memcpy(&w, &cr[f], 4);
	return w;
}
static INLINE void cr_set_field_word(u32 f, u32 w)
{
	memcpy(&cr[f], &w, 4);
}
u32 get_cpu_mode_tag();
