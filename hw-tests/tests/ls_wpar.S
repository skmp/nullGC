//write gather pipe : wpar bne vs a partial burst , whole bursts into the pi fifo
//no oracle (supervisor , gekko) , wpar/hid2[wpe] from the gekko/750cl manual , pi fifo regs from yagcd
//bne=0 w/ a partial burst is nullGC's choice : libogc's GX_BeginDispList spins on bne=0 w/ bytes left
//over a burst edge before it moves wpar , so it can't stay set for those on hardware
//real hardware notes : 2/4 assume the burst is in the fifo by the time sync completes
//ngc-no-oracle
#include "test.h"

#define PI 0xCC003000
#define PI_BASE 0x0C
#define PI_END 0x10
#define PI_WPTR 0x14
#define FIFO 0x00F00000
#define PIPE 0xCC008000

	TEST_BEGIN

	//pi fifo at FIFO (cp not linked , the bytes only land in ram)
	mfspr r30, 920
	mfspr r31, 921
	LI32 r20, PI
	LI32 r9, FIFO
	stw r9, PI_BASE(r20)
	stw r9, PI_WPTR(r20)
	LI32 r9, FIFO + 0x10000 - 4
	stw r9, PI_END(r20)
	LI32 r9, 0x0C008000
	mtspr 921, r9
	oris r9, r30, 0x4000
	mtspr 920, r9
	isync
	LI32 r21, PIPE

	//4 bytes : partial burst , bne 0 , nothing in the fifo
	LI32 r9, 0x11223344
	stw r9, 0(r21)
	sync
	mfspr r10, 921
	CHECK 1, r10, 0x0C008000
	lwz r10, PI_WPTR(r20)
	CHECK 2, r10, FIFO

	//32 more : one burst out , 4 left , bne 0
	li r22, 8
	mtctr r22
1:	stw r9, 0(r21)
	bdnz 1b
	sync
	mfspr r10, 921
	CHECK 3, r10, 0x0C008000
	lwz r10, PI_WPTR(r20)
	CHECK 4, r10, FIFO + 32

	//wpar , hid2 back (the partial burst is dropped)
	mtspr 921, r31
	mtspr 920, r30
	isync

	TEST_END
