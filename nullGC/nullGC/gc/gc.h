#pragma once
#include "types.h"
//init emulation
bool gc_init();
//reset emulation
void gc_reset(u32 reset_vector);
//terminate emulation
void gc_term();
//start emulation thread
void gc_start();
//pause emulation thread
void gc_pause();
//unpause emulation thread
void gc_unpause() ;
//wait emulation thread to end
void gc_waitend();


//set cpu core :)
#define GC_CPU_INTERPRETER 0
#define GC_CPU_DYNAREC     1
void gc_set_cpu_core(u32 core);