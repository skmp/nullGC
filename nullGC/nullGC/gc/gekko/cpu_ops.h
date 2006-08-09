#pragma once
#include "types.h"

typedef void fastcall opcode_handlerFP(u32 op);

struct cpu_opcode_entry
{
	u32 function;
	opcode_handlerFP* handler;
	u32 opcode_mask;
	u32 opcode_key;
	char* Dissasm;
};

extern opcode_handlerFP* opPtr[64];

void build_opcode_decode();