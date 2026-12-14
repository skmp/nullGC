#include "mem.h"
#include "gpipe.h"
#include "gc/cp/regs.h"
#include "gc/ai/regs.h"
#include "gc/di/regs.h"
#include "gc/exi/regs.h"
#include "gc/streamif/regs.h"
#include "gc/si/regs.h"
#include "gc/pi/regs.h"
#include "gc/pe/regs.h"
#include "gc/vi/regs.h"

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

//write gather pipe , the gx side (consumer thread) is phase 4
template<u32 sz>
void GX_FIFO_Write(u32 addr,u32 data)
{
	if (sz==1)
		gp_append<u8>((u8)data);
	else if (sz==2)
		gp_append<u16>((u16)data);
	else
		gp_append<u32>(data);
}

void gp_burst()
{
	gc_context* c=gc_ctx();
	while (c->gp_fill>=GP_BURST)
	{
		u32 base=reg_32(pi_regs,GP_PI_BASE)&0x03FFFFE0;
		u32 end=reg_32(pi_regs,GP_PI_END)&0x03FFFFE0;
		u32 wptr=reg_32(pi_regs,GP_PI_WPTR)&0x03FFFFE0;

		//buffer bytes [0,32) -> ram [wptr,wptr+32) , same layout , one copy
		if (wptr<=RAM_SIZE-GP_BURST)
			memcpy(gptr(wptr,GP_BURST),gp_ptr(c,0,GP_BURST),GP_BURST);
		else
			EMUWARN("gather pipe burst to 0x%08X , not ram",wptr);

		//end is the last burst slot (inclusive , as on hw)
		if (wptr>=end)
			wptr=base;
		else
			wptr+=GP_BURST;
		reg_32(pi_regs,GP_PI_WPTR)=wptr;

		//move the bytes that crossed down
		u32 left=c->gp_fill-GP_BURST;
		memmove(gp_ptr(c,0,left),gp_ptr(c,GP_BURST,left),left);
		c->gp_fill=left;
		c->gp_bursts++;
	}
}

void gp_reset()
{
	gc_context* c=gc_ctx();
	c->gp_fill=0;
	c->gp_bursts=0;
	memset(c->gp_buf,0,sizeof(c->gp_buf));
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
//ram (0x0/0x8/0xC 24MB) is gmem , mem_ram_pa , never gets to the handlers
void mem_map_defualt()
{
	//0xc8000000   2MB Embedded Framebuffer (EFB) , unmapped

	//0xCC000000     Hardware registers , 0x0C000000 physical
	_vmem_handler reg_rw =  _vmem_register_handler_Template(ReadMem_regs,WriteMem_regs);
	_vmem_map_handler(reg_rw,0xCC00,0xCC00);
	_vmem_map_handler(reg_rw,0x0C00,0x0C00);

	//0xe0000000 0xe0003fff 16k L2 Cache 
	//0xfff00000   1MB IPL (mapped here at bootup) 
}

//init/reset/term
bool mem_init()
{
	fverify(gmem_init());
	fverify(efb.Init(EFB_SIZE));
	
	_vmem_reset();
	return true;
}

void mem_reset()
{
	g_fill(0,0,RAM_SIZE);
	efb.Zero();
	gp_reset();
	_vmem_reset();
	mem_map_defualt();
}

void mem_term()
{
	_vmem_term();
	gmem_term();
	efb.Term();
}

//slow path , ram that straddles the end goes a byte at a time
static u64 slow_rbytes(u32 ea,u32 n)
{
	u64 rv=0;
	for (u32 i=0;i<n;i++)
		rv=(rv<<8)|mem_slow_r8(ea+i);
	return rv;
}
static void slow_wbytes(u32 ea,u64 v,u32 n)
{
	for (u32 i=0;i<n;i++)
		mem_slow_w8(ea+i,(u8)(v>>((n-1-i)*8)));
}
#define slow_straddle(ea) (mem_ram_pa(ea,1)!=0xFFFFFFFF)

u8 mem_slow_r8(u32 ea)
{
	u32 pa=mem_ram_pa(ea,1);
	if (pa!=0xFFFFFFFF)
		return g_r8(pa);
	return (u8)_vmem_RF8[_vmem_MemInfo[ea>>16]](ea);
}
u16 mem_slow_r16(u32 ea)
{
	u32 pa=mem_ram_pa(ea,2);
	if (pa!=0xFFFFFFFF)
		return g_r16(pa);
	if (slow_straddle(ea))
		return (u16)slow_rbytes(ea,2);
	return (u16)_vmem_RF16[_vmem_MemInfo[ea>>16]](ea);
}
u32 mem_slow_r32(u32 ea)
{
	u32 pa=mem_ram_pa(ea,4);
	if (pa!=0xFFFFFFFF)
		return g_r32(pa);
	if (slow_straddle(ea))
		return (u32)slow_rbytes(ea,4);
	return _vmem_RF32[_vmem_MemInfo[ea>>16]](ea);
}
//mmio has no 64 bit regs , hi word first
u64 mem_slow_r64(u32 ea)
{
	u32 pa=mem_ram_pa(ea,8);
	if (pa!=0xFFFFFFFF)
		return g_r64(pa);
	if (slow_straddle(ea))
		return slow_rbytes(ea,8);
	return ((u64)mem_slow_r32(ea)<<32) | mem_slow_r32(ea+4);
}

void mem_slow_w8(u32 ea,u8 v)
{
	u32 pa=mem_ram_pa(ea,1);
	if (pa!=0xFFFFFFFF)
		g_w8(pa,v);
	else
		_vmem_WF8[_vmem_MemInfo[ea>>16]](ea,v);
}
void mem_slow_w16(u32 ea,u16 v)
{
	u32 pa=mem_ram_pa(ea,2);
	if (pa!=0xFFFFFFFF)
		g_w16(pa,v);
	else if (slow_straddle(ea))
		slow_wbytes(ea,v,2);
	else
		_vmem_WF16[_vmem_MemInfo[ea>>16]](ea,v);
}
void mem_slow_w32(u32 ea,u32 v)
{
	u32 pa=mem_ram_pa(ea,4);
	if (pa!=0xFFFFFFFF)
		g_w32(pa,v);
	else if (slow_straddle(ea))
		slow_wbytes(ea,v,4);
	else
		_vmem_WF32[_vmem_MemInfo[ea>>16]](ea,v);
}
//the gather pipe takes 64 bit stores whole (stfd , psq_st) , other mmio gets hi word first
void mem_slow_w64(u32 ea,u64 v)
{
	u32 pa=mem_ram_pa(ea,8);
	if (pa!=0xFFFFFFFF)
		g_w64(pa,v);
	else if (slow_straddle(ea))
		slow_wbytes(ea,v,8);
	else if (gp_hit(ea))
		gp_append<u64>(v);
	else
	{
		mem_slow_w32(ea,(u32)(v>>32));
		mem_slow_w32(ea+4,(u32)v);
	}
}

static u32 dol_be32(const u8* p)
{
	return (p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
}

//parses the dol header , bss cleared , then 7 text + 11 data sections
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

	//bss first , sdk dols list .sdata/.sdata2 inside the bss range
	u32 bss=dol_be32(&temp[0xD8]);
	u32 bss_size=dol_be32(&temp[0xDC]);
	if (bss_size)
	{
		u32 pa=mem_ram_pa(bss,1);
		if (pa!=0xFFFFFFFF && bss_size<=RAM_SIZE-pa)
			g_fill(pa,0,bss_size);
		else
			printf("LoadDol: bss 0x%08X+0x%X not in ram , ignored\n",bss,bss_size);
	}

	for (int i=0;i<18;i++)
	{
		u32 offs=dol_be32(&temp[0x00+i*4]);
		u32 addr=dol_be32(&temp[0x48+i*4]);
		u32 size=dol_be32(&temp[0x90+i*4]);
		if (size==0)
			continue;
		u32 pa=mem_ram_pa(addr,1);
		if (offs>(u32)flen || size>(u32)flen-offs || pa==0xFFFFFFFF || size>RAM_SIZE-pa)
		{
			printf("LoadDol: section %d bad (0x%X+0x%X -> 0x%08X)\n",i,offs,size,addr);
			free(temp);
			return false;
		}
		g_copy_in(pa,&temp[offs],size);
	}

	if (entry)
		*entry=dol_be32(&temp[0xE0]);

	free(temp);

	return true;
}

bool IsOnRam(u32 address)
{
	return mem_ram_pa(address,1)!=0xFFFFFFFF;
}
u32 GetRamPageFromAddress(u32 RamAddress)
{
	verify(IsOnRam(RamAddress));
	return (RamAddress & RAM_MASK)/PAGE_SIZE;
}