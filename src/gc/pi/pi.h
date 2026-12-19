#pragma once
#include "types.h"
#include "pi_state.h"
#include "gc/gc_config.h"

//pi : interrupt controller (INTSR/INTMR) , cpu fifo regs (the gather pipe writes there) , reset , revision
//0xCC003000 , 32 bit regs

//INTSR/INTMR bits
#define PI_INT_ERR 0x0001//gp/bus error
#define PI_INT_RSW 0x0002//reset switch pressed
#define PI_INT_DI 0x0004
#define PI_INT_SI 0x0008
#define PI_INT_EXI 0x0010
#define PI_INT_AI 0x0020
#define PI_INT_DSP 0x0040
#define PI_INT_MEM 0x0080
#define PI_INT_VI 0x0100
#define PI_INT_PE_TOKEN 0x0200
#define PI_INT_PE_FINISH 0x0400
#define PI_INT_CP 0x0800
#define PI_INT_DEBUG 0x1000
#define PI_INT_HSP 0x2000
#define PI_INT_MASK 0x3FFF
//intsr only , reset switch state , 1 = not pressed
#define PI_RSWST 0x00010000
//sources latched in the pi itself , cleared by writing 1 to intsr , the rest are levels from the devices
#define PI_INT_W1C (PI_INT_ERR | PI_INT_RSW | PI_INT_DEBUG | PI_INT_HSP)

//register offsets
#define PI_INTSR 0x00
#define PI_INTMR 0x04
#define PI_FIFO_BASE 0x0C
#define PI_FIFO_END 0x10
#define PI_FIFO_WPTR 0x14
#define PI_FIFO_RESET 0x18
#define PI_RESET 0x24
#define PI_REVISION 0x2C

//fifo regs (pi and cp) store 32 byte aligned addresses , the wptr's wrap flag is set when the pipe wraps to base ,
//sticky . --wii-fifo the wii's (measured) : 29 bit , the flag bit 29 , a wptr write clears it (can't set it) ; else
//the gamecube's (the 2006 layout , not measured on a gamecube , choice) : 26 bit , the flag bit 26 , written w/ the
//wptr
#define PI_FIFO_ADDR (gc_cfg.wii_fifo ? 0x1FFFFFE0u : 0x03FFFFE0u)
#define PI_FIFO_WRAP (gc_cfg.wii_fifo ? 0x20000000u : 0x04000000u)

//PI_RESET bits , active low
#define PI_RESET_SYS 1//0 = hot reset
#define PI_RESET_MEM 2
#define PI_RESET_DI 4//0 = dvd drive held in reset
#define PI_RESET_INIT 7

//console revision/id register (0x2C) , no published value list : chosen to look like a retail
//flipper (id 0x2465 in the high half , revision 0xB1 low) , the sdk only branches on the low bits
#define PI_REVISION_VALUE 0x246500B1

//interrupt lines , contract:
//devices raise their PI_INT_* bit while their own (status & enable) is set , lower it when it clears
//(level semantics , acks happen at the device) , except the PI_INT_W1C sources
//pi_irq_raise/lower are atomic on intsr and may be called from any thread
//on the emulation thread they also stop the current run slice when the line goes up w/ msr[ee] ,
//so the exception is taken before the next instruction
//from another thread (gx consumer , phase 4) call pi_irq_thread_async() once at thread start :
//the update is the same atomic op , the cpu sees it at the next run slice boundary (<= CPU_SLICE cycles)
//(no scheduler access off the emulation thread)
//gc_reset/gc_term clear the pi state w/ plain stores : stop (quiesce) any other producer thread first
void pi_irq_raise(u32 bits);
void pi_irq_lower(u32 bits);
static INLINE void pi_irq_set(u32 bits, bool on)
{
	if (on)
		pi_irq_raise(bits);
	else
		pi_irq_lower(bits);
}
void pi_irq_thread_async();
//the same for the calling thread while on (inline gx drains : raises are seen at the next run slice
//boundary like the threaded ones) , returns the old setting
bool pi_irq_defer(bool on);
//intsr & intmr (& PI_INT_MASK) , any thread (both read atomically)
u32 pi_irq_active();

//an access nothing answers (unmapped bus address) , latches PI_INT_ERR
void pi_bus_error(u32 addr);

//reset switch (frontend) , pressed raises PI_INT_RSW , rswst follows
void pi_reset_switch(bool pressed);

u32 pi_read(u32 off, u32 sz);
void pi_write(u32 off, u32 v, u32 sz);

bool pi_init();
void pi_reset();
void pi_term();
