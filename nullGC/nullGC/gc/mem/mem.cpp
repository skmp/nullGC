#include "mem.h"


VArray ram;
VArray efb;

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
	//0xCC000000     CP - Command Processor 
	//0xCC001000     PE - Pixel Engine 
	//0xCC002000     VI - Video Interface 
	//0xCC003000     PI - Processor Interface (Interrupt Interface) 
	//0xCC004000     MI - Memory Interface 
	//0xCC005000     AI - Audio Interface 
	//0xCC006000     DI - DVD Interface 
	//0xCC006400     SI - Serial Interface 
	//0xCC006800     EXI - External Interface 
	//0xCC006C00     Streaming Interface 
	//0xCC008000     GX FIFO (Graphic display lists) 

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

//preswaping ?
bool LoadDol(char* filename)
{
	u32 addr=0x3000;
	
	FILE * f = fopen(filename,"rb");
	if(!f) return false;

	fseek(f,0,SEEK_END);

	int flen = ftell(f);

	u8* temp=(u8*)malloc(flen*sizeof(u8));
	fseek(f,0,SEEK_SET);
	fread(&temp[0], 1,flen, f);

	for (int i=0;i<flen;i++)
		WriteMem8(addr+i,temp[i]);
	
	free(temp);

	fclose(f);

	return true;
}
