#pragma once
#include "types.h"

#define cpu_op(opname) void fastcall cpu_opcode_##opname(u32 op)

cpu_op(addis);
cpu_op(lwz);
cpu_op(oplut31);
cpu_op(oris);
cpu_op(bx);