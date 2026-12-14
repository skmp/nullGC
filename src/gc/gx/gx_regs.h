#pragma once
#include "types.h"

//gx register maps , addresses only (bit fields are decoded by the modules that use them)
//sources : public flipper/gx register descriptions (yagcd) and what the sdk/libogc write , see the report

//cp fifo command opcodes
#define GXC_NOP 0x00
#define GXC_LOAD_CP 0x08//u8 reg , u32 value
#define GXC_LOAD_XF 0x10//u32 (n-1)<<16 | addr , n u32s
#define GXC_LOAD_INDX_A 0x20//u32 index<<16 | (n-1)<<12 | addr , array 12
#define GXC_LOAD_INDX_B 0x28//array 13
#define GXC_LOAD_INDX_C 0x30//array 14
#define GXC_LOAD_INDX_D 0x38//array 15
#define GXC_CALL_DL 0x40//u32 addr , u32 size
#define GXC_INVAL_VTX 0x48
#define GXC_LOAD_BP 0x61//u32 reg<<24 | value
#define GXC_DRAW 0x80//0x80-0xBF : prim = (op>>3)&7 , vat = op&7 , u16 count , vertices

//draw primitive , (op>>3)&7
#define GX_PRIM_QUADS 0
#define GX_PRIM_QUADS2 1//0x88 , not used by the sdk , drawn as quads
#define GX_PRIM_TRIS 2
#define GX_PRIM_STRIP 3
#define GX_PRIM_FAN 4
#define GX_PRIM_LINES 5
#define GX_PRIM_LINESTRIP 6
#define GX_PRIM_POINTS 7

//cp regs (LOAD_CP_REG address)
#define CPR_MATIDX_A 0x30//pos/nrm , tex0-3 matrix index defaults
#define CPR_MATIDX_B 0x40//tex4-7
#define CPR_VCD_LO 0x50
#define CPR_VCD_HI 0x60
#define CPR_VAT_A 0x70//+vat (0-7)
#define CPR_VAT_B 0x80
#define CPR_VAT_C 0x90
#define CPR_ARRAY_BASE 0xA0//+array (0-15)
#define CPR_ARRAY_STRIDE 0xB0

//vertex arrays (CPR_ARRAY_* index)
#define GX_ARR_POS 0
#define GX_ARR_NRM 1
#define GX_ARR_CLR0 2
#define GX_ARR_CLR1 3
#define GX_ARR_TEX0 4//4-11
#define GX_ARR_XF_A 12//12-15 , LOAD_INDX_A-D

//vcd attribute types (2 bits)
#define GX_VA_NONE 0
#define GX_VA_DIRECT 1
#define GX_VA_INDEX8 2
#define GX_VA_INDEX16 3

//vcd lo fields
#define VCD_PNMTXIDX(lo) ((lo) & 1)
#define VCD_TEXMTXIDX(lo, i) (((lo) >> (1 + (i))) & 1)
#define VCD_POS(lo) (((lo) >> 9) & 3)
#define VCD_NRM(lo) (((lo) >> 11) & 3)
#define VCD_CLR0(lo) (((lo) >> 13) & 3)
#define VCD_CLR1(lo) (((lo) >> 15) & 3)
//vcd hi
#define VCD_TEX(hi, i) (((hi) >> ((i) * 2)) & 3)

//vat a/b/c fields : component count , format , fraction shift
//format : 0 u8 1 s8 2 u16 3 s16 4 f32 , colors 0 rgb565 1 rgb888 2 rgb888x 3 rgba4444 4 rgba6666 5 rgba8888
#define VAT_POS_CNT(a) ((a) & 1)//0 xy , 1 xyz
#define VAT_POS_FMT(a) (((a) >> 1) & 7)
#define VAT_POS_SHIFT(a) (((a) >> 4) & 31)
#define VAT_NRM_CNT(a) (((a) >> 9) & 1)//0 n , 1 nbt
#define VAT_NRM_FMT(a) (((a) >> 10) & 7)
#define VAT_CLR_CNT(a, c) (((a) >> (13 + (c) * 4)) & 1)//0 rgb , 1 rgba
#define VAT_CLR_FMT(a, c) (((a) >> (14 + (c) * 4)) & 7)
#define VAT_BYTE_DEQUANT(a) (((a) >> 30) & 1)
#define VAT_NRM_IDX3(a) (((a) >> 31) & 1)//nbt w/ an index per vector
//texcoords , cnt 0 s , 1 st ; tex0 in a , 1-3 + tex4 fmt in b , tex4 shift + 5-7 in c
u32 vat_tex_cnt(const u32* vat, u32 i);
u32 vat_tex_fmt(const u32* vat, u32 i);
u32 vat_tex_shift(const u32* vat, u32 i);

//component formats
#define GX_F_U8 0
#define GX_F_S8 1
#define GX_F_U16 2
#define GX_F_S16 3
#define GX_F_F32 4
#define GX_C_RGB565 0
#define GX_C_RGB888 1
#define GX_C_RGB888X 2
#define GX_C_RGBA4444 3
#define GX_C_RGBA6666 4
#define GX_C_RGBA8888 5

//xf memory (word addresses)
#define XF_POS_MTX 0x000//0x000-0x0FF , pos/tex matrices , rows of 4 floats
#define XF_NRM_MTX 0x400//0x400-0x45F , normal matrices , rows of 3 floats
#define XF_POST_MTX 0x500//0x500-0x5FF , dual tex post matrices
#define XF_LIGHTS 0x600//0x600-0x67F , 8 lights x 16 words
#define XF_MEM_SIZE 0x800//stored words , 0x000-0x7FF
//xf regs
#define XF_REG_BASE 0x1000
#define XF_REG_SIZE 0x100//stored regs , 0x1000-0x10FF
#define XF_ERROR 0x1000
#define XF_DIAG 0x1001
#define XF_STATE0 0x1002
#define XF_STATE1 0x1003
#define XF_CLOCK 0x1004
#define XF_CLIP_DISABLE 0x1005
#define XF_PERF0 0x1006
#define XF_PERF1 0x1007
#define XF_INVTXSPEC 0x1008
#define XF_NUM_COLORS 0x1009
#define XF_AMBIENT0 0x100A//+chan
#define XF_MATERIAL0 0x100C//+chan
#define XF_COLOR_CTRL0 0x100E//+chan
#define XF_ALPHA_CTRL0 0x1010//+chan
#define XF_DUALTEX 0x1012
#define XF_MATIDX_A 0x1018
#define XF_MATIDX_B 0x1019
#define XF_VIEWPORT 0x101A//6 floats : scale x y z , offset x y z
#define XF_PROJ 0x1020//6 floats
#define XF_PROJ_TYPE 0x1026//0 perspective , 1 orthographic
#define XF_NUM_TEXGENS 0x103F
#define XF_TEXGEN 0x1040//+coord (0-7)
#define XF_POST 0x1050//+coord , dual tex post transform

//bp regs (LOAD_BP_REG address , 24 bit values)
#define BP_GENMODE 0x00//texgens , colors , tev stages , cull , ind stages , multisample
#define BP_AA_PATTERN 0x01//0x01-0x04 , multisample sample positions
#define BP_IND_MTX 0x06//0x06-0x0E , 3 indirect matrices x 3 regs
#define BP_IND_IMASK 0x0F
#define BP_IND_CMD 0x10//0x10-0x1F , per tev stage indirect setup
#define BP_SCISSOR_TL 0x20
#define BP_SCISSOR_BR 0x21
#define BP_LINE_PT 0x22//line width , point size , tex offsets
#define BP_IND_SCALE0 0x25//indirect coord scale , ind stages 0/1
#define BP_IND_SCALE1 0x26//2/3
#define BP_IND_REF 0x27//indirect stage texmap/texcoord
#define BP_TEV_ORDER 0x28//0x28-0x2F , 2 tev stages each (texmap , texcoord , color chan)
#define BP_TC_SCALE 0x30//0x30-0x3F , per texcoord s (+0) and t (+1) scale
#define BP_ZMODE 0x40
#define BP_BLEND 0x41
#define BP_CONST_ALPHA 0x42
#define BP_PE_CTRL 0x43//efb pixel/z format , z compare location
#define BP_FIELD_MASK 0x44
#define BP_DRAW_DONE 0x45//op : pe finish
#define BP_TOKEN 0x47//op : pe token , no interrupt
#define BP_TOKEN_INT 0x48//op : pe token + interrupt
#define BP_COPY_SRC 0x49//efb copy source top left
#define BP_COPY_SIZE 0x4A//source width/height - 1
#define BP_COPY_DST 0x4B//destination address >> 5
#define BP_COPY_STRIDE 0x4D//destination stride
#define BP_COPY_YSCALE 0x4E//xfb copy vertical scale
#define BP_CLEAR_AR 0x4F
#define BP_CLEAR_GB 0x50
#define BP_CLEAR_Z 0x51
#define BP_COPY 0x52//op : efb copy (to xfb or texture) , clear
#define BP_COPY_FILTER0 0x53//vertical filter coefficients
#define BP_COPY_FILTER1 0x54
#define BP_BBOX0 0x55
#define BP_BBOX1 0x56
#define BP_SCISSOR_OFS 0x59
#define BP_PRELOAD_ADDR 0x60//tmem preload source
#define BP_PRELOAD_EVEN 0x61
#define BP_PRELOAD_ODD 0x62
#define BP_PRELOAD 0x63//op : tmem preload
#define BP_TLUT_ADDR 0x64//tlut load source
#define BP_TLUT_LOAD 0x65//op : tlut load (tmem address , count)
#define BP_TEX_INVAL 0x66//op : texture cache invalidate
#define BP_PERF 0x67
#define BP_FIELD_MODE 0x68
#define BP_TX_MODE0 0x80//texture map regs , 4 maps each , maps 4-7 at +0x20 , see BP_TX
#define BP_TX_MODE1 0x84
#define BP_TX_IMAGE0 0x88//size , format
#define BP_TX_IMAGE1 0x8C//tmem even
#define BP_TX_IMAGE2 0x90//tmem odd
#define BP_TX_IMAGE3 0x94//ram address
#define BP_TX_TLUT 0x98
#define BP_TX(r, map) ((r) + ((map) & 3) + ((map) >> 2) * 0x20)
#define BP_TEV_COLOR 0xC0//0xC0-0xDF , stage s : color at +2s , alpha at +2s+1
#define BP_TEV_ALPHA 0xC1
#define BP_TEV_REG_LO 0xE0//0xE0-0xE7 , reg r : lo (r , a) at +2r , hi (b , g) at +2r+1 , konst flag
#define BP_TEV_REG_HI 0xE1
#define BP_FOG_RANGE 0xE8
#define BP_FOG_RANGE_K 0xE9//0xE9-0xED
#define BP_FOG0 0xEE//0xEE-0xF1
#define BP_FOG_COLOR 0xF2
#define BP_ALPHA_TEST 0xF3
#define BP_ZTEX0 0xF4//z texture bias
#define BP_ZTEX1 0xF5//z texture format/op
#define BP_TEV_KSEL 0xF6//0xF6-0xFD
#define BP_MASK 0xFE//write mask for the next bp write
