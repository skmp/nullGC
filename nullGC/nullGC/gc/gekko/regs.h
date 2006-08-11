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
extern u32 msr;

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