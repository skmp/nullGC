#include "cpu_ops.h"
#include "regs.h"
#include "gc\mem\mem.h"

#define simm16 ((s16)op)
#define imm16 ((u16)op)

//complex ehh ?
#define OPCODE_FIELD(bit,sz) ((op>>(31-(bit+sz-1))) & ((1<<sz)-1))

//opcode fields
#define ofA OPCODE_FIELD(11,5)
#define ofB OPCODE_FIELD(16,5)
#define ofD OPCODE_FIELD(6,5)
#define ofS ofD

#define ra  (gpr[ofA])
#define ra0 (ofA==0?0:ra)
#define rd  (gpr[ofD])
#define rs  (gpr[ofS])

#define rmem32ubi(to,rbase,s_offset) to=ReadMem32((rbase)+(s_offset))

//addis : 15 D A SIMM
cpu_op(addis)
{
	rd=ra0 + (simm16<<16);
}

//lwz 32 D A d
cpu_op(lwz)
{
	rmem32ubi(rd,ra0,simm16);
}


//oplut31 31*
cpu_op(oplut31)
{
	printf("opcode 0x%X not supported",op);
	log("");
}

//oris 25 S A UIMM
cpu_op(oris)
{
	ra=rs | (imm16<<16);
}

cpu_op(bx)
{
	log("none of the branches is implemented");
}