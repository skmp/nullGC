#pragma once
#include "types.h"

//vi state , in gc_context (gc_ctx()->vi)
//keep it small (no big buffers , they go outside the context) and host endian
struct vi_state
{
	u16 reg[0x40];//0x00-0x7F as 16 bit regs (32 bit regs : hi half at the lower offset)

	//timing , derived from the regs by vi_retime
	u32 on;//enabled , out of reset , sane timing
	u32 hlw;//samples per half line
	u32 spc;//gekko cycles per sample
	u32 hl_cyc;//gekko cycles per half line
	u32 hl_odd;//half lines of the first (odd) field
	u32 hl_even;//of the second one , 0 w/ progressive (every field is a frame)
	u64 frame_cyc;//cycles per frame (both fields when interlaced)
	u64 anchor;//cycle where half line 0 of a frame started (beam position = (now-anchor)%frame_cyc)
	u16 vct_off;//vct/hct readback while stopped
	u16 hct_off;

	u64 ev_field;//next field start (or idle blank field)
	u64 field_at;
	u64 field_done;//field_at of the last field posted (a retime at that cycle doesn't post it again)
	u64 ev_di[4];//next match of DI0-3
	u64 di_at[4];
};
