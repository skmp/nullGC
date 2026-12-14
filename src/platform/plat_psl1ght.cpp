#ifdef __PSL1GHT__
#include "plat.h"

//TODO: psl1ght backend , untested target
//threads: sysThreadCreate/sysThreadJoin (sys/thread.h)
//mutex/cond: sysMutexCreate/Lock/Unlock , sysCondCreate/Wait/Signal (sys/mutex.h , sys/cond.h)
//time: sysUsleep , sysGetSystemTime
//pages: memalign , no protection (rec_v1 page locking is unavailable there)
//vmem: reserve returns 0 , gmem then allocates ram+context only (NGC_FASTMEM_WINDOW off)
#error "plat_psl1ght.cpp: psl1ght backend not written yet"

#endif
