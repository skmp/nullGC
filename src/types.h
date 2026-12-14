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

#define NGC_PRINTF(f,a) __attribute__((format(printf,f,a)))

void ngc_msg(const char* kind,const char* file,const char* func,int line,const char* fmt,...) NGC_PRINTF(5,6);
void ngc_log_f(const char* func,const char* fmt,...) NGC_PRINTF(2,3);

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

//preswapped (^3/^2) register arrays and ram , aligned be words are host u32 , goes away w/ phase 1
//be hosts need no swizzle
#if HOST_BIG_ENDIAN
#define PRESWAP8 0
#define PRESWAP16 0
#else
#define PRESWAP8 3
#define PRESWAP16 2
#endif
typedef u16 __attribute__((may_alias,aligned(1))) u16_a;
typedef u32 __attribute__((may_alias,aligned(1))) u32_a;

static inline u16 ld_u16(const u8* p) { u16 v; memcpy(&v,p,2); return v; }
static inline u32 ld_u32(const u8* p) { u32 v; memcpy(&v,p,4); return v; }
static inline void st_u16(u8* p,u16 v) { memcpy(p,&v,2); }
static inline void st_u32(u8* p,u32 v) { memcpy(p,&v,4); }

#define read_from_arr_ret(arr,index,sz)\
	if (sz==1)\
	{\
		return ((arr)[(index)^PRESWAP8]);\
	}\
	if (sz==2)\
	{\
		return ld_u16(&((arr)[(index)^PRESWAP16]));\
	}\
	if (sz==4)\
	{\
		return ld_u32(&((arr)[(index)]));\
	}

#define write_to_arr(arr,index,sz,data)\
	if (sz==1)\
	{\
		((arr)[(index)^PRESWAP8])=(u8)(data);\
	}\
	if (sz==2)\
	{\
		st_u16(&((arr)[(index)^PRESWAP16]),(u16)(data));\
	}\
	if (sz==4)\
	{\
		st_u32(&((arr)[(index)]),(u32)(data));\
	}

//lvalues, so may_alias instead of memcpy
#define reg_8(arr,indx) ((arr)[(indx)^PRESWAP8])
#define reg_16(arr,indx) (*(u16_a*)&(arr)[(indx)^PRESWAP16])
#define reg_32(arr,indx) (*(u32_a*)&(arr)[indx])