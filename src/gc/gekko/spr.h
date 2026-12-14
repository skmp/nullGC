#pragma once
#include "types.h"
#include "gc/gc_context.h"

#define spr (gc_ctx()->spr)


#define SPR_XER	1

#define SPR_LR	8
#define lr		spr[SPR_LR] // SPR 8
#define SPR_CTR	9
#define ctr		spr[SPR_CTR]	// SPR 9
#define SPR_DEC	22
#define DEC		spr[SPR_DEC]	// SPR 22
#define SPR_SRR0	26
#define SRR0	spr[SPR_SRR0] // SPR 26
#define SPR_SRR1	27
#define SRR1	spr[SPR_SRR1] // SPR 27
#define SPR_TBL	284
#define TBL		spr[SPR_TBL] // SPR 284
#define SPR_TBU	285
#define TBU		spr[SPR_TBL] // SPR 285

#define SPR_HID0	1008
#define HID0	spr[SPR_HID0] // SPR 1008
#define SPR_HID1	1009
#define HID1	spr[SPR_HID1] // SPR 1009

//hid2 bitzz
struct HID2_struct
{
	union
	{
		struct
		{
			u32 rez:16;		//16-31 — Reserved
			u32 DQOEE:1;	//15 DQOEE DMA queue overflow error enable
			u32 DCMEE:1;	//14 DCMEE DMA cache miss error enable
			u32 DNCEE:1;	//13 DNCEE DMA access to normal cache error enable
			u32 DCHEE:1;	//12 DCHEE dcbz_l cache hit error enable
			u32 DQOERR:1;	//11 DQOERR DMA queue overflow error (sticky)
			u32 DCMERR:1;	//10 DCMERR DMA cache miss error (sticky)
			u32 DNCERR:1;	//9 DNCERR DMA access to normal cache error (sticky)
			u32 DCHERR:1;	//8 DCHERR dcbz_l cache hit error (sticky)
			u32 DMAQL:4;	//4-7 DMAQL DMA queue length (read only). The DMAQL value indicates the number of DMA commands outstanding
			u32 LCE:1;		//3 LCE Locked cache enable
			u32 PSE:1;		//2 PSE Paired single enable
			u32 WPE:1;		//1 WPE Write pipe enable
			u32 LSQE:1;		//0 LSQE Load/Store quantized enable for non-indexed format instructions
		};
		u32 full;
	};
};


#define SPR_HID2	920
#define HID2	(*(HID2_struct*)&spr[SPR_HID2]) // SPR 920

#define SPR_GQR	912
#define GQR(X)	spr[SPR_GQR + (X & 7)] // SPR 912+
#define SPR_DMAU	922
#define DMAU 	spr[SPR_DMAU] // SPR 922
#define SPR_DMAL	923
#define DMAL 	spr[SPR_DMAL] // SPR 923

#define IBAT0U  (spr[528])
#define IBAT0L  (spr[529])
#define IBAT1U  (spr[530])
#define IBAT1L  (spr[531])
#define IBAT2U  (spr[532])
#define IBAT2L  (spr[533])
#define IBAT3U  (spr[534])
#define IBAT3L  (spr[535])
#define DBAT0U  (spr[536])
#define DBAT0L  (spr[537])
#define DBAT1U  (spr[538])
#define DBAT1L  (spr[539])
#define DBAT2U  (spr[540])
#define DBAT2L  (spr[541])
#define DBAT3U  (spr[542])
#define DBAT3L  (spr[543])



void spr_reset();