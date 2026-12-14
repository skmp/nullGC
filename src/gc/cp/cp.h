#pragma once
#include "types.h"
#include "cp_state.h"

//cp : command processor , 0xCC000000 , 16 bit regs
//phase 3 : the gp is always idle (sr read idle + command idle) , fifo regs read back , no parsing ,
//no cp interrupt (PI_INT_CP) ; phase 4 (gx consumer thread) fills the cp_* hooks

#define CP_SR 0x00
#define CP_CR 0x02
#define CP_CLEAR 0x04
#define CP_PERF_SEL 0x06
#define CP_TOKEN 0x0E
#define CP_BBOX 0x10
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

//sr bits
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

//phase 4 hooks , no-ops now
//the gather pipe moved the pi wptr (32 bytes at pa) , doorbell for the consumer when linked
void cp_fifo_written(u32 wptr);
//the gp is done w/ everything queued
bool cp_idle();

u32 cp_read(u32 off, u32 sz);
void cp_write(u32 off, u32 v, u32 sz);

bool cp_init();
void cp_reset();
void cp_term();
