#pragma once
#include "types.h"

//Typedef's
//ReadMem 
typedef u32 fastcall _vmem_ReadMem8FP(u32 Address);
typedef u32 fastcall _vmem_ReadMem16FP(u32 Address);
typedef u32 fastcall _vmem_ReadMem32FP(u32 Address);
//WriteMem
typedef void fastcall _vmem_WriteMem8FP(u32 Address,u32 data);
typedef void fastcall _vmem_WriteMem16FP(u32 Address,u32 data);
typedef void fastcall _vmem_WriteMem32FP(u32 Address,u32 data);

//our own handle type :)
typedef u32 _vmem_handler;

//Functions

//init/reset/term
void _vmem_init();
void _vmem_reset();
void _vmem_term();

//functions to register and map handlers/memory
_vmem_handler _vmem_register_handler(_vmem_ReadMem8FP* read8,_vmem_ReadMem16FP* read16,_vmem_ReadMem32FP* read32, _vmem_WriteMem8FP* write8,_vmem_WriteMem16FP* write16,_vmem_WriteMem32FP* write32);

#define  _vmem_register_handler_Template(read,write) _vmem_register_handler \
									(read<1>,read<2>,read<4>,	\
									write<1>,write<2>,write<4>)	

#define  _vmem_register_handler_Template1(read,write,extra_Tparam) _vmem_register_handler \
									(read<1,extra_Tparam>,read<2,extra_Tparam>,read<4,extra_Tparam>,	\
									write<1,extra_Tparam>,write<2,extra_Tparam>,write<4,extra_Tparam>)	

#define  _vmem_register_handler_Template2(read,write,etp1,etp2) _vmem_register_handler \
									(read<1,etp1,etp2>,read<2,etp1,etp2>,read<4,etp1,etp2>,	\
									write<1,etp1,etp2>,write<2,etp1,etp2>,write<4,etp1,etp2>)	

void _vmem_map_handler(_vmem_handler Handler,u32 start,u32 end);
void _vmem_map_block(void* base,u32 start,u32 end);
void _vmem_mirror_mapping(u32 new_region,u32 start,u32 size);

//ReadMem(s)
u32 fastcall _vmem_ReadMem8(u32 Address);
u32 fastcall _vmem_ReadMem16(u32 Address);
u32 fastcall _vmem_ReadMem32(u32 Address);
//WriteMem(s)
void fastcall _vmem_WriteMem8(u32 Address,u32 data);
void fastcall _vmem_WriteMem16(u32 Address,u32 data);
void fastcall _vmem_WriteMem32(u32 Address,u32 data);


//_vmem extentions
u32* _vmem_get_ptr32(u32 addr);