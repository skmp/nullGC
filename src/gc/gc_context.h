#pragma once
#include "types.h"
#include "gc/mem/gmem.h"
#include <stddef.h>

//emulator context , lives in the guest memory allocation at mem_base+GC_CTX_OFS
//le : just above guest word 0 (base+4) , be : below base
//hot cpu state first so the dynarec reaches it w/ short [base+imm] forms

struct floatreg
{
	union
	{
		struct
		{
			f32 ps0;
			f32 ps1;
		};
		struct
		{
			u32 ps0_hex;
			u32 ps1_hex;
		};
		f64 sd;
		u64 u64_hex;
	};
};

struct msr_type
{
	//0000 0000 0000 0 POW 0 ILE EE PR FP ME FE0 SE BE FE1 0 IP IR DR 00 RI LE
	union
	{
		struct
		{
			u32 resf1:4;//0000
			u32 resf2:4;//0000
			u32 resf3:4;//0000
			u32 resb1:1;//0
			u32 POW:1;//POW
			u32 resb2:1;//0
			u32 ILE:1;//ILE
			u32 EE:1;//EE
			u32 PR:1;//PR
			u32 FP:1;//FP
			u32 ME:1;//ME
			u32 FE0:1;//FE0
			u32 SE:1;//SE
			u32 BE:1;//BE
			u32 FE1:1;//FE1
			u32 resb3:1;//0
			u32 IP:1;//IP
			u32 IR:1;//IR
			u32 DR:1;//DR
			u32 resf4:2;//00
			u32 RI:1;//RI
			u32 LE:1;//LE
		};
		u32 full;
	};
};

struct cr_struct
{
	u8 bit0;
	u8 bit1;
	u8 bit2;
	u8 bit3;
};

struct xer_struct
{
	u8 so;
	u8 ov;
	u8 ca;
	u8 byte_count;
};

//write gather pipe , 32 byte bursts + slack for the store that crosses
#define GP_BURST 32
#define GP_BUF_SIZE 64

//state shared w/ the gx thread (phase 4) , own cache line(s) , placeholders for now
struct gx_shared
{
	u32 fifo_base;
	u32 fifo_end;
	u32 fifo_wptr;
	u32 fifo_rptr;
	u32 irq_pending;
	u32 rsvd[11];
};

struct gc_context
{
	//cpu
	//fpr block is sized for 32x16 (phase 2 ps pairs) , only the first half is used now
	floatreg fpr[32];
	u64 fpr_rsvd[32];

	u32 gpr[32];
	cr_struct cr[8];
	xer_struct xer;
	u32 pc;
	msr_type msr;
	u32 fpscr;
	u32 cnt;

	//write gather pipe , fill + buffer stored like ram (byte reversed on le) so a burst is one memcpy
	u32 gp_fill;
	u32 gp_bursts;
	u8 gp_buf[GP_BUF_SIZE];

	//lr , ctr , .. are in here
	u32 spr[1024];

	//mmio register blocks , byte reversed on le like ram (see rarr_ptr)
	u8 cp_regs[0x1000];
	u8 pe_regs[0x1000];
	u8 vi_regs[0x1000];
	u8 pi_regs[0x1000];
	u8 ai_regs[0x1000];

	alignas(64) gx_shared gx;
};

//le : guest word 0 is base..base+3 , context right above it
//be : context ends at base
#if HOST_BIG_ENDIAN
#define GC_CTX_OFS (-(int)sizeof(gc_context))
#else
#define GC_CTX_OFS 4
#endif
static INLINE gc_context* gc_ctx()
{
	return (gc_context*)(mem_base + GC_CTX_OFS);
}

//offset of a field from mem_base
#define CTX_OFS(f) ((int)GC_CTX_OFS+(int)offsetof(gc_context,f))

static_assert(sizeof(gc_context) <= GC_CTX_SIZE, "gc_context grew past GC_CTX_SIZE");
static_assert(sizeof(cr_struct) == 4 && sizeof(floatreg) == 8, "cr/fpr layout");
#if HOST_BIG_ENDIAN
//ppc d16 , +-32k
#define CTX_REACH(f, n, lim) static_assert(CTX_OFS(f)>=-32768 && CTX_OFS(f)+(n)<=32767,#f " out of d16 reach")
CTX_REACH(fpr, 512 - 8, 0);
CTX_REACH(spr[1023], 0, 0);
#else
//arm vldr (+-1020) for the fprs , ldr imm12 (+-4095) for the int state
#define CTX_REACH(f, n, lim) static_assert(CTX_OFS(f)>=-(lim) && CTX_OFS(f)+(n)<=(lim),#f " out of arm reach")
CTX_REACH(fpr, 512 - 8, 1020);
#endif
CTX_REACH(gpr, 31 * 4, 4095);
CTX_REACH(cr, 28, 4095);
CTX_REACH(xer, 0, 4095);
CTX_REACH(pc, 0, 4095);
CTX_REACH(msr, 0, 4095);
CTX_REACH(spr[8], 0, 4095);//lr
CTX_REACH(spr[9], 0, 4095);//ctr
CTX_REACH(gp_fill, 0, 4095);
CTX_REACH(gp_buf, GP_BUF_SIZE - 8, 4095);
