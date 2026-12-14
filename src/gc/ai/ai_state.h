#pragma once
#include "types.h"

//ai state , in gc_context (gc_ctx()->ai)
//keep it small (no big buffers , they go outside the context) and host endian
struct ai_state
{
	u32 cr;//AICR , stored bits (SCRESET is an action)
	u32 vr;//AIVR
	u32 it;//AIIT
	//AISCNT = cnt_base + samples since cnt_t0 at the stream rate (while PSTAT) , computed when read
	u32 cnt_base;
	u64 cnt_t0;
	u64 ev;//AIIT match event
};
