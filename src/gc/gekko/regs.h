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
u32 get_cpu_mode_tag();
