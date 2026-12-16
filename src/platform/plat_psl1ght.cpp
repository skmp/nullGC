#ifdef __PSL1GHT__
#include "plat.h"

//TODO: psl1ght backend , untested target
//files: sysFsOpen/sysFsLseek/sysFsRead/sysFsWrite (sys/file.h) , needs __thread (pi.cpp , pi_irq_thread_async)
//threads: sysThreadCreate/sysThreadJoin/sysThreadYield (sys/thread.h)
//mutex/cond: sysMutexCreate/Lock/Unlock , sysCondCreate/Wait/Signal/SignalAll (sys/mutex.h , sys/cond.h) ,
//  the gx fifo consumer (gc/gx/gx_fifo.cpp) needs them + a thread , until then run it w/ --gx-inline
//time: sysUsleep , sysGetSystemTime
//cpus: plat_cpu_count , the ppu's 2 hw threads (the gx spin shares the core w/ its smt sibling , or 1,1,1 lowers
//  its priority ; 1 turns the spin off)
//pages: memalign , no protection (rec_v1 page locking is unavailable there)
//vmem: reserve returns 0 , gmem then allocates ram+context only (NGC_FASTMEM_WINDOW off)
#error "plat_psl1ght.cpp: psl1ght backend not written yet"

#endif
