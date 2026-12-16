#pragma once
#include "types.h"
#include "pe_state.h"

//pe : pixel engine regs , 0xCC001000 , 16 bit regs
//config regs read back (the gx backend reads them for efb peek/poke) , token/finish interrupts come from the
//gx command stream through the hooks below , perf counters read 0

#define PE_CFG 0x00
#define PE_ISR 0x0A
#define PE_TOKEN 0x0E
#define PE_PERF 0x10
#define PE_PERF_END 0x30

//isr bits
#define PE_ISR_TOKEN_EN 1
#define PE_ISR_FINISH_EN 2
#define PE_ISR_TOKEN 4//status , write 1 to ack
#define PE_ISR_FINISH 8//status , write 1 to ack

//bp token (0x48 : token + irq , 0x47 : token only) / draw done (0x45) reached , the gx consumer calls these
//(its thread : pi_irq_thread_async there) , atomic on the pe state
void pe_raise_token(u16 token);
void pe_set_token(u16 token);
void pe_draw_done();
//finish latency : the hw signals a draw done only after it went down the whole pipe (cp , xf , su , ras ,
//tev , pe) behind all the drawing before it , microseconds . the gx here takes no emulated time , so
//w/o it a finish could land while a token irq the cpu hasn't taken yet is still pending , and a handler
//that writes the isr back as it read it acks both (the finish is lost)
//the draw dones the gx did are taken at the cpu side sync points (gx_poll / gx_sync , the same point in
//both gx modes) and their status bit + pi line go up gc_cfg.pe_finish_delay cycles later , in order ,
//0 : right there . tokens stay w/o latency (one behind a pending finish goes ahead of it)
//2048 is an empirical stand-in , not measured on a console nor taken from any doc : fixed from the cpu
//sync , not scaled w/ the gp work queued before the draw done (a guest that syncs , then runs longer
//than this w/ ee off before taking a pending token irq would still lose the finish)
#define PE_FINISH_DELAY 2048//~4 us
void pe_sync();
//finish status bit + pi line now (pe_sync / tests)
void pe_raise_finish();

//observer (the sw renderer trace , --gx-trace) : the raises above and the cpu's reads / acks of PE_ISR and
//PE_TOKEN , 0 : none . ev PE_OBS_* , v : the token | isr enables << 16 (raises) , the reg (reads) , the value
//(isr writes)
enum
{
	PE_OBS_FINISH,
	PE_OBS_TOKEN,
	PE_OBS_TOKEN_INT,
	PE_OBS_RD,
	PE_OBS_WR_ISR,
};
extern void (*pe_obs)(u32 ev, u32 v);

u32 pe_read(u32 off, u32 sz);
void pe_write(u32 off, u32 v, u32 sz);

bool pe_init();
void pe_reset();
void pe_term();
