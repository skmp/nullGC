#pragma once
#include "types.h"
#include "cp_state.h"

//cp : command processor , 0xCC000000 , 16 bit regs , the mmio side
//the fifo consumer and command decode are gc/gx (gx.h) : sr , rptr/wptr/dist read back from its live state ,
//fifo config / cr writes park the consumer while they change (gx_park) , the cp irq (PI_INT_CP) comes from
//there too (breakpoint , watermarks)

#define CP_SR 0x00
#define CP_CR 0x02
#define CP_CLEAR 0x04
#define CP_PERF_SEL 0x06
#define CP_TOKEN 0x0E
#define CP_BBOX 0x10//0x10-0x16 : read 0 , the bounding box is pe 0x10-0x16
#define CP_FIFO 0x20
#define CP_FIFO_END 0x40

//CP_FIFO regs , index into cp_state.fifo
#define CP_F_BASE 0
#define CP_F_END 1
#define CP_F_HIWM 2
#define CP_F_LOWM 3
#define CP_F_DIST 4
#define CP_F_WPTR 5
#define CP_F_RPTR 6
#define CP_F_BP 7

//register write masks (measured , wii) : fifo reg halves (the high half as wide as PI_FIFO_ADDR , pi.h) , cr
#define CP_F_LO_MASK 0xFFE0
#define CP_F_HI_MASK (PI_FIFO_ADDR >> 16)
#define CP_CR_MASK 0x3F

//sr bits , rd idle : the cp read pointer is on the write pointer , cmd idle : the cp is not inside a command
#define CP_SR_OVF 1
#define CP_SR_UNF 2
#define CP_SR_RD_IDLE 4
#define CP_SR_CMD_IDLE 8
#define CP_SR_BP 16

//cr bits
#define CP_CR_RD_EN 1
#define CP_CR_BP_EN 2
#define CP_CR_OVF_INT 4
#define CP_CR_UNF_INT 8
#define CP_CR_LINK 16
#define CP_CR_BP_INT 32

u32 cp_read(u32 off, u32 sz);
void cp_write(u32 off, u32 v, u32 sz);

//pi fifo reset (PI_FIFO_RESET) , after the consumer dropped what it was in (gx_fifo_abort)
void cp_fifo_reset();

bool cp_init();
void cp_reset();
void cp_term();
