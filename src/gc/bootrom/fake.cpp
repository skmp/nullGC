#include "fake.h"
#include "gc/mem/mem.h"

#define BUS_CLOCK_SPEED				0x09A7EC80 // 162 MHz
#define GEKKO_CLOCK_SPEED			0x1Cf7C580 // 486 MHz
#define CONSOLE_TYPE_RETAIL1		0x00000001 // Console - Retail Version
#define CONSOLE_TYPE_HW2_PB			0x00000002 // Console - HW2 Production Board
#define CONSOLE_TYPE_LATEST_PB		0x00000003 // Console - Latest Production Board
#define ARENA_LO					0x80403100 // Actually can vary by game...
#define ARENA_HI					0x81600000 // ...
#define SIZE_OF_RAM					0x01800000 // 24Mb
#define MAGIC_NORMAL				0x0D15EA5E
#define MAGIC_JTAG					0xE5207C22
#define CONTEXT_PHYSICAL			0x00238980 // GX SDK Demos
#define CONTEXT_LOGICAL				0x80238980 // GX SDK Demos

#define DOLPHIN_MAGIC				( 0x80000020 )
#define DOLPHIN_VERSION				( 0x80000024 )
#define DOLPHIN_RAM_SIZE			( 0x80000028 )
#define DOLPHIN_CONSOLE_TYPE		( 0x8000002C )
#define DOLPHIN_ARENALO				( 0x80000030 )
#define DOLPHIN_ARENAHI				( 0x80000034 )
#define DOLPHIN_FST					( 0x80000038 )
#define DOLPHIN_FST_LENGTH			( 0x8000003C )
#define DOLPHIN_DEBUG				( 0x80000040 )
#define DOLPHIN_SIM_RAM_SIZE		( 0x800000F0 )
#define DOLPHIN_GEKKOBUS			( 0x800000F8 )
#define DOLPHIN_GEKKOCLOCK			( 0x800000FC )
#define DOLPHIN_CONTEXT_PHYSICAL	( 0x800000C0 )
#define DOLPHIN_CONTEXT_LOGICAL		( 0x800000D4 )

//low memory is ram , no mmio dispatch needed
#define lowmem_w32(ea,v) g_w32((ea)&0x1FFFFFFF,v)

void bootrom_fakeboot()
{
	lowmem_w32(DOLPHIN_CONSOLE_TYPE,	CONSOLE_TYPE_LATEST_PB);
	lowmem_w32(DOLPHIN_ARENALO,			ARENA_LO);
	lowmem_w32(DOLPHIN_ARENAHI,			ARENA_HI);
	lowmem_w32(DOLPHIN_FST,				0x817fB660);			// BAM3K
	lowmem_w32(DOLPHIN_FST_LENGTH,		0x000049A0);			// ...
	lowmem_w32(DOLPHIN_RAM_SIZE,		SIZE_OF_RAM);
	lowmem_w32(DOLPHIN_SIM_RAM_SIZE,	SIZE_OF_RAM);
	lowmem_w32(DOLPHIN_GEKKOBUS,		BUS_CLOCK_SPEED);
	lowmem_w32(DOLPHIN_GEKKOCLOCK,		GEKKO_CLOCK_SPEED);
	lowmem_w32(DOLPHIN_MAGIC,			MAGIC_NORMAL);
	lowmem_w32(DOLPHIN_CONTEXT_PHYSICAL,CONTEXT_PHYSICAL);
	lowmem_w32(DOLPHIN_CONTEXT_LOGICAL,	CONTEXT_LOGICAL);
}