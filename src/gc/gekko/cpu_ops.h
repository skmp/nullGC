#pragma once
#include "types.h"

typedef void opcode_handlerFP(u32 op);

#include "gisa.h"

#define opcd(opname) cpu_opcode_##opname
//indexed by gisa::decode() op id
extern opcode_handlerFP* const cpu_op_table[gisa::GOP_COUNT + 1];
extern const char* const cpu_op_name[gisa::GOP_COUNT + 1];

//one handler per gisa_ops.def row , defined in its group's cpu_ops_<group>.cpp
#define X(n, m, p, f, mm, v) void cpu_opcode_##n(u32 op);
#include "gisa_ops.def"
#undef X
void cpu_opcode_i_nimp(u32 op);
