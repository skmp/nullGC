#pragma once
#include "types.h"

//Typedef's
//ReadMem 
typedef u32 _vmem_ReadMem8FP(u32 Address);
typedef u32 _vmem_ReadMem16FP(u32 Address);
typedef u32 _vmem_ReadMem32FP(u32 Address);
//WriteMem
typedef void _vmem_WriteMem8FP(u32 Address,u32 data);
typedef void _vmem_WriteMem16FP(u32 Address,u32 data);
typedef void _vmem_WriteMem32FP(u32 Address,u32 data);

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

//tables , used by the inline read/write functions
//upper 16b of the address , <0x10000 is a handler index , else a host pointer to the 64k block
extern unat _vmem_MemInfo[0x10000];

extern _vmem_ReadMem8FP*		_vmem_RF8[0x1000];
extern _vmem_WriteMem8FP*		_vmem_WF8[0x1000];
extern _vmem_ReadMem16FP*		_vmem_RF16[0x1000];
extern _vmem_WriteMem16FP*		_vmem_WF16[0x1000];
extern _vmem_ReadMem32FP*		_vmem_RF32[0x1000];
extern _vmem_WriteMem32FP*		_vmem_WF32[0x1000];

//ReadMem(s)
static INLINE u32 _vmem_ReadMem8(u32 Address)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		return _vmem_RF8[e](Address);
	return ((u8*)e)[(Address&0xFFFF)^PRESWAP8];
}
static INLINE u32 _vmem_ReadMem16(u32 Address)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		return _vmem_RF16[e](Address);
	u16 rv;
	memcpy(&rv,(u8*)e+((Address&0xFFFF)^PRESWAP16),2);
	return rv;
}
static INLINE u32 _vmem_ReadMem32(u32 Address)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		return _vmem_RF32[e](Address);
	u32 rv;
	memcpy(&rv,(u8*)e+(Address&0xFFFF),4);
	return rv;
}
//WriteMem(s)
static INLINE void _vmem_WriteMem8(u32 Address,u32 data)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		_vmem_WF8[e](Address,data);
	else
		((u8*)e)[(Address&0xFFFF)^PRESWAP8]=(u8)data;
}
static INLINE void _vmem_WriteMem16(u32 Address,u32 data)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		_vmem_WF16[e](Address,data);
	else
	{
		u16 v=(u16)data;
		memcpy((u8*)e+((Address&0xFFFF)^PRESWAP16),&v,2);
	}
}
static INLINE void _vmem_WriteMem32(u32 Address,u32 data)
{
	unat e=_vmem_MemInfo[Address>>16];
	if (e<0x10000)
		_vmem_WF32[e](Address,data);
	else
		memcpy((u8*)e+(Address&0xFFFF),&data,4);
}