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

//block ending ops (gisa::ends_block) end the interpreter's guest block : ctx.ileft = 1 (gekko_int.cpp) .
//the rule stays in gisa , the table wraps the ops from their flags . the branches (hot) do it themselves
template<opcode_handlerFP* h>
static void endb(u32 op)
{
	h(op);
	blk_end();
}
static void endb_mtspr(u32 op)
{
	cpu_opcode_mtspr(op);
	if (gisa::mtspr_ends(gisa::spr_num(op)))
		blk_end();
}

//op flags column (the F_ names are gisa's)
namespace gisa
{
static constexpr u32 op_flags[GOP_COUNT] = {
#define X(n, m, p, f, mm, v) (f),
#include "gisa_ops.def"
#undef X
};
}// namespace gisa
//the table entry : the handler , or its block end wrapper
template<opcode_handlerFP* h, u32 id>
static constexpr opcode_handlerFP* oph()
{
	if (id == gisa::GOP_mtspr)
		return endb_mtspr;
	if ((gisa::op_flags[id] & (gisa::F_ENDBLK | gisa::F_BRANCH)) == gisa::F_ENDBLK)
		return endb<h>;
	return h;
}

//dispatch table , indexed by gisa::decode() op id
opcode_handlerFP* const cpu_op_table[gisa::GOP_COUNT + 1] = {
#define X(n, m, p, f, mm, v) oph<cpu_opcode_##n, gisa::GOP_##n>(),
#include "gisa_ops.def"
#undef X
	cpu_opcode_i_nimp
};

const char* const cpu_op_name[gisa::GOP_COUNT + 1] = {
#define X(n, m, p, f, mm, v) m,
#include "gisa_ops.def"
#undef X
	"invalid"
};
