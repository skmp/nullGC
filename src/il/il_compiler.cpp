#include "il_compiler.h"
#include "il.h"

typedef void fastcall il_compileFP(il_op* op);

#define ilch_nm(name) il_compile_handler##name
#define ilch(name) void fastcall ilch_nm(name) (il_op* op)

void ilc_init();
extern il_compileFP* ilc_h[il_op::op_count];

void* fastcall bb_link_compile_inject_F_stub()
{
	return 0;
}
void* fastcall bb_link_compile_inject_T_stub()
{
	return 0;
}
void  ilc_BlockSuspended(CompiledBlockInfo* block)
{
}

CompiledBlockInfo* ilc_Compile_BB(BasicBlock* block)
{
	ilc_init();

	CompiledBasicBlock* cBB= new CompiledBasicBlock();
	cBB->cbi.block_type=COMPILED_BASIC_BLOCK;

	block->SetCompiledBlockInfo(cBB);
	u32 op_cnt=block->ilst.op_count();

	for (u32 oi=0;oi<op_cnt;oi++)
	{
		block->ilst[oi];
	}

	//yay?
	return &cBB->cbi;
}

ilch(nimp)
{
	ngc_log("ILC : not implemented");
}
ilch(mov)
{
	ngc_log("ILC : not implemented");
}
ilch(add)
{
	ngc_log("ILC : not implemented");
}
ilch(call)
{
	ngc_log("ILC : not implemented");
}
ilch(setCC)
{
	ngc_log("ILC : not implemented");
}
ilch(readm)
{
	ngc_log("ILC : not implemented");
}
ilch(writem)
{
	ngc_log("ILC : not implemented");
}

il_compileFP* ilc_h[il_op::op_count] = 
{
	ilch_nm(nimp),ilch_nm(nimp),ilch_nm(nimp),ilch_nm(nimp)
};

void setH(il_op::il_ops op,il_compileFP* handler)
{
	ilc_h[op]=handler;
}

bool ilc_table_init=false;
void ilc_init()
{
	if (ilc_table_init)
		return;
	ilc_table_init=true;

	setH(il_op::op_mov		,ilch_nm(mov));
	setH(il_op::op_add		,ilch_nm(add));
	setH(il_op::op_call		,ilch_nm(call));
	setH(il_op::op_setCC	,ilch_nm(setCC));
	setH(il_op::op_readm	,ilch_nm(readm));
	setH(il_op::op_writem	,ilch_nm(writem));
}