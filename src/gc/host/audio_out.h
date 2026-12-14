#pragma once
#include "types.h"

//audio sink , the emulation thread pushes interleaved stereo s16 frames (l , r , host endian)
//at 'rate' hz (32000 / 48000) , the ai/dsp feed it at the emulated rate
void audio_sink_push(const s16* lr, u32 frames, u32 rate);

//frontend sink , called from audio_sink_push on the emulation thread , 0 = null sink
//(it must not block for long : queue and return)
typedef void audio_sink_fn(const s16* lr, u32 frames, u32 rate);
void audio_sink_set(audio_sink_fn* fn);

//--wav file : the pushed stream is also written there (rate of the first push)
bool audio_out_init();
void audio_out_reset();
void audio_out_term();
