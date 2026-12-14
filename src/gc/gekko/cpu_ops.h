#pragma once
#include "types.h"

typedef void opcode_handlerFP(u32 op);

#include "gekko_decode.inc"

#define opcd(opname) cpu_opcode_##opname
extern opcode_handlerFP* const cpu_op_table[GOP_COUNT + 1];
extern const char* const cpu_op_name[GOP_COUNT + 1];

//one handler per gekko_ops.inc entry , defined in its group's cpu_ops_<group>.cpp
#define GEKKO_OP(n, d, p, m, k) void cpu_opcode_##n(u32 op);
#include "gekko_ops.inc"
#undef GEKKO_OP
void cpu_opcode_i_nimp(u32 op);
