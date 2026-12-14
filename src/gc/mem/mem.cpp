#include "mem.h"
#include "gc/cp/regs.h"
#include "gc/ai/regs.h"
#include "gc/di/regs.h"
#include "gc/exi/regs.h"
#include "gc/streamif/regs.h"
#include "gc/si/regs.h"
#include "gc/pi/regs.h"
#include "gc/pe/regs.h"
#include "gc/vi/regs.h"

VArray ram;
VArray efb;

//guess memory interface belongs to mem.cpp
template<u32 sz>
u32 MI_Read(u32 addr)
{
	return 0;
}

template<u32 sz>
void MI_Write(u32 addr,u32 data)
{
}

//let's get a read from gx fifo , and then think about implementing it ...
//to start with , are reads possible even? :p
template<u32 sz>
u32 GX_FIFO_Read(u32 addr)
{
	ngc_log("Z0mg time to implement gx fifo");
	return 0;
}

//let's get a write to gx fifo , and then think about implementing it ...
template<u32 sz>
void GX_FIFO_Write(u32 addr,u32 data)
{
	ngc_log("Z0mg time to implement gx fifo");
}

template<u32 sz>
u32 ReadMem_regs(u32 addr)
{
	switch(addr & 0xF000)
	{
		//0xCC000000     CP - Command Processor 
	case 0x0000:
		return CP_Read<sz>(addr);

		//0xCC001000     PE - Pixel Engine 
	case 0x1000:
		return PE_Read<sz>(addr);

		//0xCC002000     VI - Video Interface 
	case 0x2000:
		return VI_Read<sz>(addr);

		//0xCC003000     PI - Processor Interface (Interrupt Interface) 
	case 0x3000:
		return PI_Read<sz>(addr);

		//0xCC004000     MI - Memory Interface 
	case 0x4000:
		return MI_Read<sz>(addr);

		//0xCC005000     AI - Audio Interface
	case 0x5000:
		return AI_Read<sz>(addr);

		//0xCC006000     DI - DVD Interface
		//0xCC006400     SI - Serial Interface
		//0xCC006800     EXI - External Interface 
		//0xCC006C00     Streaming Interface 
	case 0x6000:
		switch(addr & 0xC00)
		{
		case 0x000:
			return DI_Read<sz>(addr);

		case 0x400:
			return SI_Read<sz>(addr);

		case 0x800:
			return EXI_Read<sz>(addr);

		case 0xC00:
			return StreamIf_Read<sz>(addr);
		}
		break;

		//0xCC008000     GX FIFO (Graphic display lists) 
	case 0x8000:
		return GX_FIFO_Read<sz>(addr);	//is that even possible ?
	}

	printf("unmapped reg read 0x%X [%d]\n",addr,sz);
	return 0;
}

template<u32 sz>
void WriteMem_regs(u32 addr,u32 data)
{
	switch(addr & 0xF000)
	{
		//0xCC000000     CP - Command Processor 
	case 0x0000:
		CP_Write<sz>(addr,data);
		return;

		//0xCC001000     PE - Pixel Engine 
	case 0x1000:
		PE_Write<sz>(addr,data);
		return;

		//0xCC002000     VI - Video Interface 
	case 0x2000:
		VI_Write<sz>(addr,data);
		return;

		//0xCC003000     PI - Processor Interface (Interrupt Interface) 
	case 0x3000:
		PI_Write<sz>(addr,data);
		return;

		//0xCC004000     MI - Memory Interface 
	case 0x4000:
		MI_Write<sz>(addr,data);
		return;

		//0xCC005000     AI - Audio Interface
	case 0x5000:
		AI_Write<sz>(addr,data);
		return;

		//0xCC006000     DI - DVD Interface
		//0xCC006400     SI - Serial Interface
		//0xCC006800     EXI - External Interface 
		//0xCC006C00     Streaming Interface 
	case 0x6000:
		switch(addr & 0xC00)
		{
		case 0x000:
			DI_Write<sz>(addr,data);
			return;

		case 0x400:
			SI_Write<sz>(addr,data);
			return;

		case 0x800:
			EXI_Write<sz>(addr,data);
			return;

		case 0xC00:
			StreamIf_Write<sz>(addr,data);
			return;
		}
		break;

		//0xCC008000     GX FIFO (Graphic display lists) 
	case 0x8000:
		GX_FIFO_Write<sz>(addr,data);
		return;
	}
	printf("unmapped reg  write 0x%X= 0x%X [%d]\n",addr,data,sz);
}

//do default memmap ;)
void mem_map_defualt()
{
	//0x00000000 0x017fffff 24MB Physical address of the RAM 
	_vmem_map_block(ram.data,0x0000,0x017F);
	
	//0x80000000 0x817fffff 24MB Logical address of the RAM, cached 
	_vmem_map_block(ram.data,0x8000,0x817F);

	//0xC0000000 0xC17fffff 24MB Logical address of the RAM, not cached 
	_vmem_map_block(ram.data,0xC000,0xC17F);

	//0xc8000000   2MB Embedded Framebuffer (EFB) 

	//0xCC000000     Hardware registers 
	_vmem_handler reg_rw =  _vmem_register_handler_Template(ReadMem_regs,WriteMem_regs);
	_vmem_map_handler(reg_rw,0xCC00,0xCC00);

	//0xe0000000 0xe0003fff 16k L2 Cache 
	//0xfff00000   1MB IPL (mapped here at bootup) 
}

//init/reset/term
bool mem_init()
{
	fverify(ram.Init(RAM_SIZE));
	fverify(efb.Init(EFB_SIZE));
	
	_vmem_reset();
	return true;
}

void mem_reset()
{
	ram.Zero();
	efb.Zero();
	_vmem_reset();
	mem_map_defualt();
}

void mem_term()
{
	_vmem_term();
	ram.Term();
	efb.Term();
}

static u32 dol_be32(const u8* p)
{
	return (p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
}

//preswaping ? yeah ;)
//parses the dol header , 7 text + 11 data sections , bss is left as is (ram is zeroed on reset)
bool LoadDol(const char* filename,u32* entry)
{
	FILE * f = fopen(filename,"rb");
	if(!f) return false;

	fseek(f,0,SEEK_END);
	long flen = ftell(f);
	fseek(f,0,SEEK_SET);

	if (flen<0x100)
	{
		fclose(f);
		return false;
	}

	u8* temp=(u8*)malloc(flen);
	if (!temp || fread(temp,1,flen,f)!=(size_t)flen)
	{
		free(temp);
		fclose(f);
		return false;
	}
	fclose(f);

	for (int i=0;i<18;i++)
	{
		u32 offs=dol_be32(&temp[0x00+i*4]);
		u32 addr=dol_be32(&temp[0x48+i*4]);
		u32 size=dol_be32(&temp[0x90+i*4]);
		if (size==0)
			continue;
		if (offs>(u32)flen || size>(u32)flen-offs)
		{
			printf("LoadDol: section %d out of file (0x%X+0x%X)\n",i,offs,size);
			free(temp);
			return false;
		}
		for (u32 j=0;j<size;j++)
			WriteMem8(addr+j,temp[offs+j]);
	}

	if (entry)
		*entry=dol_be32(&temp[0xE0]);

	free(temp);

	return true;
}

bool IsOnRam(u32 address)
{
	if (address<=0x017fffff)
		return true;
	else if (address>=0x80000000 && address<=0x817fffff)
		return true;
	else
		return false;
}
u32 GetRamPageFromAddress(u32 RamAddress)
{
	verify(IsOnRam(RamAddress));
	return (RamAddress & RAM_MASK)/PAGE_SIZE;
}