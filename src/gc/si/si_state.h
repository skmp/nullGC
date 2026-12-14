#pragma once
#include "types.h"

//si state , in gc_context (gc_ctx()->si)
//keep it small (no big buffers , they go outside the context) and host endian
struct si_chan
{
	u32 out;//SICnOUTBUF as written (cmd<<16|out0<<8|out1)
	u32 cmd;//the poll command in use (out copied by SISR WR / vblank copy)
	u32 inh;//SICnINBUFH , bytes 0-3 of the last poll reply (+ ERRSTAT/ERRLATCH)
	u32 inl;//SICnINBUFL , bytes 4-7
	u32 need_origin;//pad : reports 'get origin' until an origin/recalibrate command
};

struct si_state
{
	si_chan ch[4];
	u32 poll;//SIPOLL
	u32 comcsr;//SICOMCSR , RDSTINT is computed
	u32 sr;//SISR , WR is never stored
	u32 exilk;//SIEXILK
	u8 io[128];//communication buffer , 0x80-0xFF , guest byte order

	//timing (see si.cpp)
	u64 poll_ev;
	u64 xfer_ev;
	u64 field_start;//cycle the current field started
	u64 line_cyc;//line period of the current field
	u32 field;//vi fields seen
	u32 poll_k;//polls done this field
	u32 xfer_sr;//SISR error bits of the running COMCSR transfer , set when it ends
};
