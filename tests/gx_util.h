#pragma once
#include "types.h"
#include "gc/gx/gx_regs.h"

//gx unit test helpers (any tests/gx_*.cpp) : a linked cp fifo fed through the gather pipe , like a game
//gxt_mode resets the machine w/ the consumer inline or threaded , the emit helpers write the pipe
//(0xCC008000) , gxt_flush pads w/ nops to the burst edge and syncs , after it the gx state
//(gx_cpr , gx_xf , gx_bp , gx_stats , the backend) is safe to read from the test thread

//check macros w/ a per file counter , each test file defines static int fails
#define GXT_CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n", __FILE__, __LINE__, #c); } } while (0)
#define GXT_EQ(a, b) do { u64 _a = (u64)(a), _b = (u64)(b); if (_a != _b) { fails++; printf("FAIL %s:%d : %s == %s : got 0x%llx want 0x%llx\n", __FILE__, __LINE__, #a, #b, (unsigned long long)_a, (unsigned long long)_b); } } while (0)

//gc_reset w/ the consumer inline (true) or on its thread , then a fifo at base (physical) of size bytes ,
//linked , read enabled
void gxt_mode(bool inl, u32 base = 0x00400000, u32 size = 0x10000);
//fifo regs (pi + cp) , cr = RD_EN | LINK
void gxt_fifo(u32 base, u32 size);

void gxt_u8(u32 v);
void gxt_u16(u32 v);
void gxt_u32(u32 v);
void gxt_f32(f32 v);
void gxt_bp(u32 reg, u32 v);
void gxt_cp(u32 reg, u32 v);
//n xf words from addr
void gxt_xf(u32 addr, u32 n, const u32* w);
void gxt_draw(u32 prim, u32 vat, u32 n);
//pads the gathered bytes w/ nops to a whole burst , then gx_sync
void gxt_flush();
//bytes emitted since gxt_fifo (cp stream offset)
u32 gxt_ofs();

//cp mmio
u32 gxt_cp_rptr();
u32 gxt_cp_wptr();
u32 gxt_cp_dist();
u16 gxt_cp_sr();
void gxt_cp_cr(u16 v);
