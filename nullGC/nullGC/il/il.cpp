#include "il.h"

//il_op
size_t il_op::pack_to(u32* stream)
{
	*stream++=opcode;
	*stream++=flags.full;

	return 2;
}
size_t il_op::un_packfrom(u32* stream)
{
	opcode=*stream++;
	flags.full=*stream++;

	return 2;
}

//il_stream
bool il_stream::unpack(u32* packed_stream)
{
	verify(*packed_stream++==0x1FEED330);
	
	u32 ic=*packed_stream++;
	reserve(ic);
	for (u32 i=0;i<ic;i++)
	{
		il_op t;
		packed_stream+=t.un_packfrom(packed_stream);
		Emit(&t);
	}
	verify(*packed_stream==ic);

	return true;
}
void il_stream::pack(u32** packed_stream,u32* size)
{
	u32* ptr=*packed_stream=(u32*)malloc(op_count()*sizeof(il_op)*2);
	u32 sz=0;
	ptr[sz++]=0x1FEED330;
	ptr[sz++]=op_count();
	for (u32 i=0;i<op_count();i++)
	{
		sz+=_Myfirst[i].pack_to(&ptr[sz]);
	}
	ptr[sz++]=op_count();
	*size=sz;
}
void set_const(il_op* op, u32 ci,u32 csnt)
{
	if (ci==1)
	{
		op->flags.imm1=1;
		op->imm1=csnt;
	}
	else if (ci==2)
	{
		op->flags.imm2=1;
		op->imm2=csnt;
	}
	else if (ci==3)
	{
		op->flags.imm3=1;
		op->imm3=csnt;
	}
	else if (ci==4)
	{
		op->flags.imm4=1;
		op->imm4=csnt;
	}
	else
	{
		die("ci not valid");
	}
}
void set_reg(il_op* op, u32 ri,ppc_reg reg)
{
	if (reg!=reg_none)
	{
		if (ri==0)
		{
			op->dest=(u16)reg;
			op->flags.rdest=1;
		}
		else if (ri==1)
		{
			op->reg1=(u16)reg;
			op->flags.reg1=1;
		}
		else if (ri==2)
		{
			op->reg2=(u16)reg;
			op->flags.reg2=1;
		}
		else if (ri==3)
		{
			op->reg3=(u16)reg;
			op->flags.reg3=1;
		}
		else
		{
			die("ri not valid");
		}
	}
}
void set_il_flags(il_op* op,il_ft flagt)
{
	if (flagt==PreserveFlags)
		op->flags.PreserveFlags=1;
	else
		op->flags.PreserveFlags=0;
	
	if (flagt==SetFlags)
		op->flags.PreserveFlags=1;
	else
		op->flags.PreserveFlags=0;
}

void il_stream::add(ppc_reg dest,ppc_reg reg1,u32 imm1,il_ft flagt)
{
}
void il_stream::add(ppc_reg dest,ppc_reg reg1,ppc_reg reg2,il_ft flagt)
{
	//add cant preserve flags 
	verify(flagt!=PreserveFlags);
	verify(dest!=reg_none);

	il_op op;
	set_reg(&op,0,dest);

	set_reg(&op,1,reg1);
	set_reg(&op,2,reg2);
	set_il_flags(&op,flagt);
}
void il_stream::SetCC(ppc_reg dest,il_ft flagt)
{
	//add cant preserve flags 
	verify(flagt!=PreserveFlags);
	verify(dest!=reg_none);

	il_op op;
	set_reg(&op,0,dest);

	set_il_flags(&op,flagt);
}

void il_stream::Emit(il_op* op)
{
	push_back(*op);
}
u32 il_stream::op_count()
{
	return size();
}

