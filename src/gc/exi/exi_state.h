#pragma once
#include "types.h"

//exi state , in gc_context (gc_ctx()->exi) , host endian
//sram contents (battery backed , survives resets) live outside , in exi_ipl.cpp

//one channel , the 5 registers + transfer bookkeeping
struct exi_chan
{
	u32 csr;//EXI_CSR_* stored bits (ext is computed)
	u32 mar;//dma address
	u32 len;//dma length
	u32 cr;//EXI_CR_* , tstart reads 1 while busy
	u32 data;//immediate data , msb first on the wire
	u32 data_in;//immediate result , lands in data at completion
	u32 sel;//selected device (0-2) , EXI_NOSEL when none
	u32 ext;//a device sits in the slot (EXT bit)
	u64 done_ev;//completion event while busy
};

//ch0 dev1 : ipl rom / rtc / sram / uart
struct exi_ipl_state
{
	u32 cmd;//command word , shifted in msb first
	u32 ncmd;//command bytes seen since select
	u32 addr;//byte address , increments per data byte
	u32 wr;//command bit 31 , a write
	u32 uart;//the command addressed the uart , data bytes are console text
	u32 rtc_base;//rtc seconds at rtc_cyc
	u64 rtc_cyc;
	u32 sram_wr;//sram written since select
};

//ch0 dev2 , ch2 dev0 : ad16
struct exi_ad16_state
{
	u32 have_cmd;
	u32 cmd;
	u32 widx;//data bytes written / read since the command
	u32 ridx;
	u32 reg;//the 32 bit trace register
};

struct exi_state
{
	exi_chan ch[3];
	u8 kind[3][3];//EXI_DEV_* per [channel][device]
	exi_ipl_state ipl;
	exi_ad16_state ad16[2];//0 : ch0 dev2 , 1 : ch2 dev0
};
