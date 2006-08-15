#pragma once
#include "types.h"

union il_op_flags
{
	struct
	{
		u32 Type:4;

		u32 rdest:1;
		u32 reg1:1;
		u32 reg2:1;
		u32 reg3:1;
		
		u32 imm1:1;
		u32 imm2:1;
		u32 imm3:1;
		u32 imm4:1;

		u32 SetFlags:1;
		u32 PreserveFlags:1;
	};
	u32 full;
};

struct il_op
{
	il_op_flags flags;

	u32 opcode;

	u16 dest;

	u16 reg1;
	u16 reg2;
	u16 reg3;

	u32 imm1;
	u32 imm2;
	u32 imm3;
	u32 imm4;

	size_t pack_to(u32* stream);
	size_t un_packfrom(u32* stream);
};

enum il_ft
{
	SetFlags,
	PreserveFlags,
	Default
};

enum ppc_reg
{
	reg_none
};
struct il_stream : private vector<il_op>
{
	bool unpack(u32* packed_stream);
	void pack(u32** packed_stream,u32* size);
	void Emit(il_op* op);
	u32 op_count();
	il_op& operator[](size_type _Pos)
	{
		return (*(vector<il_op>*)this)[_Pos];
	}

	//opcodezzz
	void il_stream::mov(ppc_reg dest,u32 imm1,il_ft flagt)
	{
	}
	void il_stream::mov(ppc_reg dest,ppc_reg reg1,il_ft flagt)
	{
	}
	void il_stream::add(ppc_reg dest,ppc_reg reg1,u32 imm1,il_ft flagt);
	void il_stream::add(ppc_reg dest,ppc_reg reg1,ppc_reg reg2,il_ft flagt);
	void il_stream::SetCC(ppc_reg dest,il_ft flagt);
};

