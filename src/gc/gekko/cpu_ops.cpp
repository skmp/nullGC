//opcode dispatch , the handlers are split by group :
//cpu_ops_int.cpp integer , cpu_ops_ls.cpp load/store/cache/mmu , cpu_ops_br.cpp branch/cr/spr/system
//cpu_ops_fp.cpp scalar fp , cpu_ops_ps.cpp paired singles
#include "cpu_ops_common.h"

void i_nimp(const char* text, u32 op)
{
	cpu_invalid_op(text, op);
}

cpu_op(i_nimp)
{
	i_nimp("Unkwon opcode", op);
}

//dispatch table , indexed by gekko_decode() op id
opcode_handlerFP* const cpu_op_table[GOP_COUNT + 1] = {
#define GEKKO_OP(n, d, p, m, k) cpu_opcode_##n,
#include "gekko_ops.inc"
#undef GEKKO_OP
	cpu_opcode_i_nimp
};

const char* const cpu_op_name[GOP_COUNT + 1] = {
#define GEKKO_OP(n, d, p, m, k) d,
#include "gekko_ops.inc"
#undef GEKKO_OP
	"invalid"
};
