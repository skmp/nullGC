#pragma once
#include "types.h"
#include "spr.h"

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

extern u32 gpr[32];
extern floatreg fpr[32];

extern u32 cnt;
extern u32 fpscr;
extern u32 pc;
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
extern msr_type msr;

void set_cr(u32 nv);
u32 get_cr();
struct cr_struct
{
	u8 bit0;
	u8 bit1;
	u8 bit2;
	u8 bit3;
};
extern cr_struct cr[8];

void set_xer(u32 nv);
u32 get_xer();
struct xer_struct
{
	u8 so;
	u8 ov;
	u8 ca;
	u8 byte_count;
};

extern xer_struct xer;
extern u8* cr_rev_index[32];
#define cr_bit(x) (*cr_rev_index[x])
u32 get_cpu_mode_tag();