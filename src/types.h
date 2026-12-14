#pragma once

//Basic types :)
#include "basic_types.h"

//basic includes from runtime lib
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

//used to be asm-only functions / msvc calling conventions, gone
#define naked
#define fastcall

#if defined(DEBUG) && DEBUG
//force
#define INLINE inline
//sugest
#define SINLINE
#else
//force
#define INLINE inline __attribute__((always_inline))
//sugest
#define SINLINE inline
#endif

#define NGC_PRINTF(f, a) __attribute__((format(printf,f,a)))

void ngc_msg(const char* kind, const char* file, const char* func, int line, const char* fmt, ...) NGC_PRINTF(5, 6);
void ngc_log_f(const char* func, const char* fmt, ...) NGC_PRINTF(2, 3);

#define EMUERROR(...) ngc_msg("Error",__FILE__,__func__,__LINE__,__VA_ARGS__)
#define EMUERROR2 EMUERROR
#define EMUERROR3 EMUERROR
#define EMUERROR4 EMUERROR

#define EMUWARN(...) ngc_msg("Warning",__FILE__,__func__,__LINE__,__VA_ARGS__)
#define EMUWARN2 EMUWARN
#define EMUWARN3 EMUWARN
#define EMUWARN4 EMUWARN

#define MAJOR_VER 0
#define MINOR_VER 1

#define VER_STRING "none"

#define dbgbreak __builtin_trap()

#define verify(x) do { if (!(x)) { printf("Verify Failed  : " #x "\n in %s -> %s : %d \n",__func__,__FILE__,__LINE__); dbgbreak; } } while(0)
#define die(reason) do { printf("Fatal error : " #reason "\n in %s -> %s : %d \n",__func__,__FILE__,__LINE__); dbgbreak; } while(0)
#define fverify verify

//was log(), clashes w/ <cmath>
#define ngc_log(...) ngc_log_f(__func__,__VA_ARGS__)

#include "stdclass.h"
