#pragma once
#include "types.h"
#include "sw_trace_fmt.h"

//sw renderer trace (--gx-trace file , off by default) : what the sw renderer did , in its order , for the
//fpga texture traffic study (docs/fpga/TRACE.md has the format , fpga/trace/ reads it) . tracing never
//changes a pixel ; off , the renderer pays one predictable branch per quad

//the hooks (sw/) , sw_trc : recording now
extern bool sw_trc;
void sw_trc_open(const char* file, u32 skip, u32 count);
void sw_trc_close();
struct gx_quad;
struct gx_prim;
void sw_trc_draw(const struct gx_snap* st, u32 ntri);
void sw_trc_tile(u32 tile, u32 nprim, u32 batch);
void sw_trc_prim(u32 id, const gx_prim* p, s32 tx0, s32 ty0, s32 tx1, s32 ty1);
//runs the pe on q (sw_pe_quad) and records it
void sw_trc_quad(gx_quad* q);
void sw_trc_op(const struct gx_snap* st, u32 reg);
void sw_trc_sync();
void sw_trc_efb(u32 x, u32 y, bool z, bool w, u32 v);
void sw_trc_reset();
