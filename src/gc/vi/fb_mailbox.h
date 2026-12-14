#pragma once
#include "types.h"

//frame mailbox , emulation thread posts , frontend (main thread) takes
//still the old DrawFB format : 640x480 host u32 xrgb read straight from ram
#define FB_WIDTH 640
#define FB_HEIGHT 480

//frontends call this before gc_start , else DrawFB only counts frames
void fb_mailbox_enable(bool en);
//emulation thread
void DrawFB(u32* ptr);
//copies the latest frame to dst (FB_WIDTH*FB_HEIGHT u32) , false if no new frame since last call
bool fb_mailbox_take(u32* dst);
//frames posted so far
u32 fb_frame_count();
