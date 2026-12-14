#pragma once
#include "types.h"
#include "exi.h"

//exi devices , dispatched by kind (exi_state.kind) , their state is in exi_state or static
//the core calls select/deselect on chip select edges and xfer once per immediate transfer ,
//dma in chunks (a device sees a byte stream , chunk borders mean nothing)
//xfer : buf holds len bytes in wire order , mode EXI_WRITE : the cpu's bytes ,
//EXI_READ : the device fills them , EXI_RDWR : the device replaces them w/ what it shifted out

enum exi_dev_kind
{
	EXI_DEV_NONE,//nothing , reads 0
	EXI_DEV_IPL,
	EXI_DEV_AD16,
	EXI_DEV_GECKO,
	EXI_DEV_MEMCARD,
	EXI_DEV_KINDS
};

struct exi_dev_ops
{
	void (*select)(u32 ch, u32 dev);
	void (*deselect)(u32 ch, u32 dev);
	void (*xfer)(u32 ch, u32 dev, u8* buf, u32 len, u32 mode);
};

extern const exi_dev_ops exi_ipl_ops;
extern const exi_dev_ops exi_ad16_ops;
extern const exi_dev_ops exi_gecko_ops;
extern const exi_dev_ops exi_memcard_ops;

//ipl rom fonts , yay0 (generated from src/gc/exi/iplfont_*.bin)
extern const u8 iplfont_ansi[];
extern const u32 iplfont_ansi_size;
extern const u8 iplfont_sjis[];
extern const u32 iplfont_sjis_size;

//ipl , init loads the sram (--sram) , reset sets the rtc , term saves
bool exi_ipl_init();
void exi_ipl_reset();
void exi_ipl_term();
//sram defaults + checksum (unit tests)
void exi_sram_defaults(u8* s);
void exi_sram_checksum(u8* s);
