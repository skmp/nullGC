#pragma once
#include "types.h"
#include "gc/gx/backend.h"
#include "gc/gx/setup/setup.h"
#include <webgpu/webgpu.h>

//webgpu gx backend (module webgpu/ , gx thread) : the sw renderer's model on a gpu , compute only (no render
//targets , no fixed function raster) , bit exact w/ the sw backend (the golden model)
//
//  draw : gx_prim_setup (setup/ , shared) per triangle , records + the snapshot (a state slot , deduped by seq)
//    are queued ; wg_flush bins them (gx_bin) , uploads prims/tile lists/states and runs raster_main : one
//    workgroup per non empty 32x32 tile , one invocation per 2x2 quad , every invocation walks the tile's
//    list in order (order correct w/o atomics) and keeps its 4 efb pixels in registers
//  op : flush , then the copy module (BP_COPY) or the tex module (BP_PRELOAD , BP_TLUT_LOAD , BP_TEX_INVAL)
//  sync : flush + wait for the queue ; peek/poke : a whole fb readback , cached until the gpu writes again
//
//threads : the backend entry points take wg_mtx , every wgpu call is made w/ it held (gx thread , the cpu
//thread in --gx-inline or for peek/poke while the gx side is idle) , so one thread at a time uses the
//device/queue . waiting : callbacks in AllowProcessEvents mode + a wgpuInstanceProcessEvents loop (standard
//webgpu.h , wgpu-native 29 has no wgpuInstanceWaitAny)
//
//modules (parallel work , each owns its .cpp + .wgsl) and what they implement :
//  raster+pe : wg_pe.cpp (wg_pe_state) , wgsl/raster.wgsl , wgsl/pe.wgsl
//  tev+ind : wg_tev.cpp (wg_tev_state) , wgsl/tev.wgsl
//  tex+tc : wg_tex.cpp (wg_tex_*) , wgsl/tex.wgsl
//  copy : wg_copy.cpp (wg_copy_*) , wgsl/copy.wgsl
//the wgsl interface between them is described in wgsl/common.wgsl

//bindings (group 0 , every pipeline , wgsl/common.wgsl)
#define WG_B_FB 0//rw : the efb , sw/sw.h's layout : GX_EFB_W x GX_EFB_H color words , then as many z words
#define WG_B_TC 1//rw : texture cache , raw guest bytes (tex module)
#define WG_B_PRIM 2//r : gx_prim records
#define WG_B_TILE 3//r : tile lists
#define WG_B_ST 4//r : state slots
#define WG_B_OUT 5//rw : copy output , guest bytes (copy module)
#define WG_B_PRM 6//uniform : per dispatch parameters (wg_run)
#define WG_NB 7

#define WG_FB_WORDS (GX_EFB_W * GX_EFB_H * 2)
#define WG_FB_BYTES (WG_FB_WORDS * 4)
//tc : [WG_TC_TMEM , + 1mb) tmem (byte i of tmem is byte i of the buffer) , the rest is the tex module's
//(103mb : tmem + tex_int.h TEX_BUDGET + TEX_COST_MAX , the most the cached raw bytes can take , checked in wg_tex.cpp)
#define WG_TC_BYTES (103 << 20)
#define WG_TC_TMEM 0
//prims per flush
#define WG_MAX_PRIMS 16384
//tile lists : word 0 the number n of non empty tiles , entry i (words 4 + 4i ..) : tile , start , count , 0 ;
//prim indices from WG_TL_IDX (start is relative to it) ; workgroup i of raster_main does entry i
#define WG_TL_IDX (4 + 4 * GX_TILES)
#define WG_TL_MAX (WG_MAX_PRIMS * 8)
#define WG_TL_WORDS (WG_TL_IDX + WG_TL_MAX)
//state slots , WG_ST_WORDS each (prim.st is the slot) :
#define WG_ST_WORDS 512
#define WG_MAX_ST 256
#define WG_SW_BP 0//bp[256]
#define WG_SW_TEVREG 256//tevreg[2][8] (gx_types.h)
#define WG_SW_SEQ 272
#define WG_SW_OFSX 273//scissor offset (efb = su - ofs)
#define WG_SW_OFSY 274
#define WG_SA_PE 288//32 words , wg_pe_state
#define WG_SA_TEV 320//64 , wg_tev_state
#define WG_SA_TEX 384//128 , wg_tex_state
//copy output , then the copy ring (2kb , never cleared) and the source grid (1024 x 1024 words)
#define WG_OUT_BYTES (4 << 20)
#define WG_OUT_RING WG_OUT_BYTES
#define WG_OUT_GRID (WG_OUT_RING + 2048)
//the bounding box (wgsl/pe.wgsl pe_bbox) : l r t b , then those of the pixels counted since the last fold , per tile
#define WG_OUT_BB (WG_OUT_GRID + (4 << 20))
#define WG_OUT_BB_WORDS (4 + GX_TILES * 4)
#define WG_OUT_ALL (WG_OUT_BB + WG_OUT_BB_WORDS * 4)
//params : 64 words
#define WG_PRM_WORDS 64

//device (wg_dev.cpp)
extern WGPUInstance wg_inst;
extern WGPUDevice wg_dev;
extern WGPUQueue wg_q;
extern WGPUBuffer wg_buf[WG_NB];
bool wg_dev_init();//false : no adapter/device (message printed)
extern bool wg_no_adapter;//the last init failed for lack of an adapter/device (not a setup / shader error)
void wg_dev_term();
//a compute pipeline for an entry point of the shader source (all modules' wgsl) , cached , 0 : error
WGPUComputePipeline wg_pipeline(const char* entry);
//params (n words) + one dispatch , submitted (queue order)
void wg_run(WGPUComputePipeline p, const u32* prm, u32 n, u32 gx, u32 gy, u32 gz);
//buffer <- host , queue ordered
void wg_write(u32 b, u64 ofs, const void* src, u32 n);
//buffer -> host , waits for everything submitted before
void wg_read(u32 b, u64 ofs, void* dst, u32 n);
//queue idle
void wg_wait_idle();

//backend (wg.cpp)
extern gx_backend gx_be_webgpu;
//pending draws -> gpu (submitted , not waited for)
void wg_flush();
//the fb on the host , read back when the gpu wrote it since the last call ; writes through wg_fb_put
const u32* wg_fb_get();
//fb words [i , i + n) of the shadow (the caller changed them) -> gpu
void wg_fb_put(u32 i, u32 n);
//the gpu changed the fb (a module's pass)
void wg_fb_dirty();
//copy output [ofs , ofs + n) -> guest ram pa
void wg_out_to_ram(u32 ofs, u32 pa, u32 n);

//module hooks : fill a state slot's aux words (called once per slot , st valid during the call) . all are
//called w/ the backend lock held ; _term may follow a failed or partial init (no adapter)
void wg_pe_state(const gx_snap* st, u32* aux);
void wg_tev_state(const gx_snap* st, u32* aux);
//tex : resolve maps 0-7 to tc (uploading raw bytes) , may call wg_flush before reusing tc space
bool wg_tex_init();
void wg_tex_reset();
void wg_tex_term();
void wg_tex_state(const gx_snap* st, u32* aux);
void wg_tex_op(const gx_snap* st, u32 reg);//BP_PRELOAD , BP_TLUT_LOAD , BP_TEX_INVAL
void wg_tc_ram_written(u32 pa, u32 n);//an efb copy wrote guest ram
void wg_tc_xfb_copied();//an xfb copy : drops the slots wg_tc_ram_written kept
//copy : BP_COPY (draws flushed) , results in guest ram (wg_out_to_ram) + tc before it returns
bool wg_copy_init();
void wg_copy_term();
void wg_copy(const gx_snap* st);
//during wg_tc_ram_written from a texture copy : guest bytes [pa , pa + n) are in the out buffer at *ofs (for a
//direct tc write , not used by the tex module yet) ; false : not (wholly) from the copy's output
bool wg_copy_out(u32 pa, u32 n, u32* ofs);
//the copy ring <- set (SW_RING_BYTES , sw_copy_ring's layout)
void wg_copy_ring(const u8* set);

//the whole fb (color + z words) -> dst , takes the backend lock (compare backend)
void wg_fb_copy(u32* dst);

//compare backend (wg_cmp.cpp)
extern gx_backend gx_be_cmp;
