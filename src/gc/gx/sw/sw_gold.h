#pragma once
#include "types.h"
#include "sw_gold_fmt.h"

//golden vectors (--gx-golden file , off by default) : the sw renderer's work turned into the fpga command
//stream of docs/fpga/COMMANDS.md (what the arm side will send : segments w/ tile lists , prim and state
//records , copies , tmem loads , fences) , the guest ram bytes those commands read , and the expected
//results after each barrier (efb tiles , copy output , tmem) . format : docs/fpga/GOLDEN.md , read by
//fpga/common/ . recording never changes a pixel ; off , the backend pays one predictable branch per call

//the hooks (sw.cpp) , sw_gold : --gx-golden given
extern bool sw_gold;
void sw_gold_open(const char* file, u32 skip, u32 count);
void sw_gold_close();
void sw_gold_reset();
//before the draw is rasterized , the sw state (sw_tev , sw_tex) already set up from st
void sw_gold_draw(const struct gx_snap* st, const struct gx_tri* t, u32 n);
//around a bp operation (post : after it ran)
void sw_gold_op(const struct gx_snap* st, u32 reg, bool post);
void sw_gold_sync();
//cpu efb access , before a poke writes : raw the efb word read / about to be written , v the cpu's value
void sw_gold_efb(u32 x, u32 y, bool z, bool w, u32 raw, u32 v);
