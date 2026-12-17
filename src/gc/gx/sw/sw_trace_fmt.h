#pragma once

//sw renderer trace format (sw_trace.h writes it , fpga/trace/ reads it , docs/fpga/TRACE.md describes it) ,
//no includes so readers outside the emulator can use it as is
//
//file : little endian u32 words . a 6 word header (GXT_MAGIC , GXT_VERSION , efb w , efb h , tile , 0) then
//records : a header word (type | payload words << 8) and its payload . readers skip types they don't know

#define GXT_MAGIC 0x5458474E//"NGXT"
#define GXT_VERSION 1

enum
{
	GXT_STATE = 1,//render state , before the first draw that uses it
	GXT_DRAW,//a draw (gx_backend draw)
	GXT_TILE,//a tile's list of one bin batch (<= 256 triangles of a draw)
	GXT_PRIM,//a triangle of the tile list
	GXT_QUAD,//a 2x2 quad of the triangle , w/ its fetches
	GXT_FETCH,//a texture sample of the quad (follows its quad)
	GXT_COPY,//efb copy (xfb / texture) + clear
	GXT_PRELOAD,//tmem preload
	GXT_TLUT,//tlut load
	GXT_INVAL,//texture cache invalidate
	GXT_SYNC,//draw done / token
	GXT_EFB,//cpu efb peek / poke
	GXT_RESET,//gc reset
	GXT_END,//last record , totals
	GXT_PE,//a token / draw done raise , or a cpu read / ack of the pe status or token (sync observed)
	GXT_NTYPES
};

//GXT_PE word 0
#define GXT_PE_FINISH 0//draw done raised , word 1 : isr enables << 16
#define GXT_PE_TOKEN 1//token set (no irq) , word 1 : token | isr enables << 16
#define GXT_PE_TOKEN_INT 2//token + irq raised , word 1 : as above
#define GXT_PE_RD 3//cpu read of PE_ISR / PE_TOKEN , word 1 : the reg
#define GXT_PE_WR_ISR 4//cpu write of PE_ISR (ack / enables) , word 1 : the value

//state flags (GXT_STATE word 13)
#define GXT_S_ZEN 0x1
#define GXT_S_ZUPD 0x2
#define GXT_S_EARLY 0x4//z before texturing (zcomploc)
#define GXT_S_BLEND 0x8
#define GXT_S_LOGIC 0x10
#define GXT_S_SUB 0x20//older traces , the subtract bit does nothing
#define GXT_S_CUPD 0x40
#define GXT_S_AUPD 0x80
#define GXT_S_DSTA 0x100
#define GXT_S_DITHER 0x200
#define GXT_S_FOG 0x400
#define GXT_S_AKILL 0x800//the alpha test can kill
#define GXT_S_ZTEX 0x1000//z texture

//fetch flags (GXT_FETCH word 0 bits 16-23)
#define GXT_F_LIN 0x1//4 taps a level
#define GXT_F_TRI 0x2//levels l0 , l0 + 1
#define GXT_F_TMEM 0x4//tmem addresses
#define GXT_F_NONE 0x8//no texture , no taps
#define GXT_F_IND 0x10//indirect stage sample
#define GXT_F_DEP 0x20//coordinates depend on an indirect texel
