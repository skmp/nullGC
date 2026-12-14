#pragma once
#include "types.h"
#include "pe_state.h"

//pe : pixel engine regs , 0xCC001000 , 16 bit regs
//phase 3 : config regs read back , token/finish interrupts work through the hooks below
//(no efb access , perf counters read 0)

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

//bp token (0x48) / draw done (0x45) reached , phase 4 calls these from the gx thread
//(pi_irq_thread_async there) , atomic on the pe state
void pe_raise_token(u16 token);
void pe_raise_finish();

u32 pe_read(u32 off, u32 sz);
void pe_write(u32 off, u32 v, u32 sz);

bool pe_init();
void pe_reset();
void pe_term();
