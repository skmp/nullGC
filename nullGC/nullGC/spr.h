#pragma once
#include "types.h"

extern u32 spr[1024];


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
//#define TBL		ireg.spr[I_TBL] // SPR 284
#define SPR_TBU	285
//#define TBU		ireg.spr[I_TBU] // SPR 285

#define SPR_HID0	1008
#define HID0	spr[SPR_HID0] // SPR 1008
#define SPR_HID1	1009
#define HID1	spr[SPR_HID1] // SPR 1009
#define SPR_HID2	920
#define HID2	spr[SPR_HID2] // SPR 920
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
#define DBAT1L  (ireg.spr[539])
#define DBAT2U  (spr[540])
#define DBAT2L  (spr[541])
#define DBAT3U  (spr[542])
#define DBAT3L  (spr[543])



void spr_reset();