#pragma once
#include "types.h"

//di state , in gc_context (gc_ctx()->di)
//the disc image itself (file handle) lives outside the context , di.cpp
struct di_state
{
	u32 sr;//0x00 DISR , DI_SR_*
	u32 cvr;//0x04 DICVR , DI_CVR_*
	u32 cmd[3];//0x08..0x10 DICMDBUF0-2
	u32 mar;//0x14 DIMAR
	u32 len;//0x18 DILENGTH
	u32 cr;//0x1C DICR , DI_CR_*
	u32 imm;//0x20 DIIMMBUF
	u32 err;//drive error (sense) , DI_ERR_* , read by request error
	u32 motor;//spindle running
	u32 op;//DI_OP_* of the command in flight
	u64 ev;//completion event , 0 = idle
	u64 head;//disc offset where the last read ended (seek model)
};
