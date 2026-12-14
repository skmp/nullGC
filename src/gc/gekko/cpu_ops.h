#pragma once
#include "types.h"

typedef void opcode_handlerFP(u32 op);

#include "gekko_decode.inc"

#define opcd(opname) cpu_opcode_##opname
extern opcode_handlerFP* const cpu_op_table[GOP_COUNT+1];
extern const char* const cpu_op_name[GOP_COUNT+1];