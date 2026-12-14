#pragma once
#include "types.h"

//sdl2 frontend , runs on the os main thread , the core never includes sdl
bool sdl_frontend_init();
//pumps events and presents frames until the cpu stops or the window is closed (-> gc_stop)
void sdl_frontend_run();
void sdl_frontend_term();
