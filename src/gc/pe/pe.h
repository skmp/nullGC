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
