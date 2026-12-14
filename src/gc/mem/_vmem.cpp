//This is based/adapted from nullDC _vmem.
//It has some exentions and works for 32b big endian fully aligned memory :)
//ram is gmem now , this only dispatches the slow path to handlers
//new memory mapping code ..."_vmem" ... Don't ask where i got the name , it somehow poped on my head :p
//
#include "_vmem.h"
#include "gc/pi/pi.h"
//#define printf(  )

//top registed handler
_vmem_handler _vmem_lrp;

//handler tables
_vmem_ReadMem8FP* _vmem_RF8[0x1000];
_vmem_WriteMem8FP* _vmem_WF8[0x1000];

_vmem_ReadMem16FP* _vmem_RF16[0x1000];
_vmem_WriteMem16FP* _vmem_WF16[0x1000];

_vmem_ReadMem32FP* _vmem_RF32[0x1000];
_vmem_WriteMem32FP* _vmem_WF32[0x1000];

//upper 16b of the address
u16 _vmem_MemInfo[0x10000];

//default mem handlers ;) , the pi latches a bus error for them
//defualt read handlers
u32 _vmem_ReadMem8_not_mapped(u32 addresss)
{
	pi_bus_error(addresss);
	printf("Read8 from 0x%X, not mapped [_vmem default handler]\n", addresss);
	return 0xD3;
}
u32 _vmem_ReadMem16_not_mapped(u32 addresss)
{
	pi_bus_error(addresss);
	printf("Read16 from 0x%X, not mapped [_vmem default handler]\n", addresss);
	return 0xC0D3;
}
u32 _vmem_ReadMem32_not_mapped(u32 addresss)
{
	pi_bus_error(addresss);
	printf("Read32 from 0x%X, not mapped [_vmem default handler]\n", addresss);
	return 0xDEADC0D3;
}
//defualt write handers
void _vmem_WriteMem8_not_mapped(u32 addresss, u32 data)
{
	pi_bus_error(addresss);
	printf("Write8 to 0x%X=0x%X, not mapped [_vmem default handler]\n", addresss, data);
}
void _vmem_WriteMem16_not_mapped(u32 addresss, u32 data)
{
	pi_bus_error(addresss);
	printf("Write16 to 0x%X=0x%X, not mapped [_vmem default handler]\n", addresss, data);
}
void _vmem_WriteMem32_not_mapped(u32 addresss, u32 data)
{
	pi_bus_error(addresss);
	printf("Write32 to 0x%X=0x%X, not mapped [_vmem default handler]\n", addresss, data);
}
//code to register handlers
//0 is considered error :)
_vmem_handler _vmem_register_handler(
_vmem_ReadMem8FP* read8,
_vmem_ReadMem16FP* read16,
_vmem_ReadMem32FP* read32,

_vmem_WriteMem8FP* write8,
_vmem_WriteMem16FP* write16,
_vmem_WriteMem32FP* write32)
{
	_vmem_handler rv = _vmem_lrp++;

	_vmem_RF8[rv] = read8 == 0 ? _vmem_ReadMem8_not_mapped : read8;
	_vmem_RF16[rv] = read16 == 0 ? _vmem_ReadMem16_not_mapped : read16;
	_vmem_RF32[rv] = read32 == 0 ? _vmem_ReadMem32_not_mapped : read32;

	_vmem_WF8[rv] = write8 == 0 ? _vmem_WriteMem8_not_mapped : write8;
	_vmem_WF16[rv] = write16 == 0 ? _vmem_WriteMem16_not_mapped : write16;
	_vmem_WF32[rv] = write32 == 0 ? _vmem_WriteMem32_not_mapped : write32;

	return rv;
}

//map a registed handler to a mem region :)
void _vmem_map_handler(_vmem_handler Handler, u32 start, u32 end)
{
	verify(start < 0x10000);
	verify(end < 0x10000);
	verify(start <= end);
	for (u32 i = start; i <= end; i++)
	{
		_vmem_MemInfo[i] = Handler;
	}
}
//init/reset/term
void _vmem_init()
{
	_vmem_reset();
}

void _vmem_reset()
{
	//clear read tables
	memset(_vmem_RF8, 0, sizeof(_vmem_RF8));
	memset(_vmem_RF16, 0, sizeof(_vmem_RF16));
	memset(_vmem_RF32, 0, sizeof(_vmem_RF32));
	//clear write tables
	memset(_vmem_WF8, 0, sizeof(_vmem_WF8));
	memset(_vmem_WF16, 0, sizeof(_vmem_WF16));
	memset(_vmem_WF32, 0, sizeof(_vmem_WF32));
	//clear meminfo table
	memset(_vmem_MemInfo, 0, sizeof(_vmem_MemInfo));

	//reset registation index
	_vmem_lrp = 0;

	//register default functions (0) for slot 0 :)
	verify(_vmem_register_handler(0, 0, 0, 0, 0, 0) == 0);
}

void _vmem_term()
{
}