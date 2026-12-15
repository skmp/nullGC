#pragma once
#include "types.h"
#include "gc/gc_context.h"
#include "bits.h"

#define spr (gc_ctx()->spr)

//spr numbers (750cl / gekko)
#define SPR_XER 1
#define SPR_LR 8
#define SPR_CTR 9
#define SPR_DSISR 18
#define SPR_DAR 19
#define SPR_DEC 22
#define SPR_SDR1 25
#define SPR_SRR0 26
#define SPR_SRR1 27
#define SPR_TBRL 268	//mftb reads
#define SPR_TBRU 269
#define SPR_SPRG0 272
#define SPR_SPRG1 273
#define SPR_SPRG2 274
#define SPR_SPRG3 275
#define SPR_EAR 282
#define SPR_TBL 284	//mtspr writes
#define SPR_TBU 285
#define SPR_PVR 287
#define SPR_IBAT0U 528	//528-535 ibat0u..ibat3l , 536-543 dbat0u..dbat3l
#define SPR_DBAT0U 536
#define SPR_GQR0 912	//912-919
#define SPR_HID2 920
#define SPR_WPAR 921
#define SPR_DMAU 922
#define SPR_DMAL 923
#define SPR_UMMCR0 936
#define SPR_UPMC1 937
#define SPR_UPMC2 938
#define SPR_USIA 939
#define SPR_UMMCR1 940
#define SPR_UPMC3 941
#define SPR_UPMC4 942
#define SPR_MMCR0 952
#define SPR_PMC1 953
#define SPR_PMC2 954
#define SPR_SIA 955
#define SPR_MMCR1 956
#define SPR_PMC3 957
#define SPR_PMC4 958
#define SPR_HID0 1008
#define SPR_HID1 1009
#define SPR_IABR 1010
#define SPR_DABR 1013
#define SPR_L2CR 1017
#define SPR_ICTC 1019
#define SPR_THRM1 1020
#define SPR_THRM2 1021
#define SPR_THRM3 1022

//gekko pvr
#define GEKKO_PVR 0x00083214

//junction temperature the tau sees , degrees c
#define GEKKO_TEMP 40

//plain storage , tb/dec are not in spr[] (gekko/timer.h) , xer is split (regs.h)
//lr ctr srr0/1 gqr hid2 wpar live in the context's hot area (gc_context.h) , their spr[] slots are unused
#define lr (gc_ctx()->spr_lr)
#define ctr (gc_ctx()->spr_ctr)
#define DSISR spr[SPR_DSISR]
#define DAR spr[SPR_DAR]
#define SRR0 (gc_ctx()->spr_srr0)
#define SRR1 (gc_ctx()->spr_srr1)
#define HID0 spr[SPR_HID0]
#define HID1 spr[SPR_HID1]
#define HID2 (gc_ctx()->spr_hid2)
#define WPAR (gc_ctx()->spr_wpar)
#define DMAU spr[SPR_DMAU]
#define DMAL spr[SPR_DMAL]
#define GQR(X) (gc_ctx()->spr_gqr[(X) & 7])

//storage of spr n , the hot ones are outside spr[]
static INLINE u32* spr_ref(u32 n)
{
	gc_context* c = gc_ctx();
	switch (n)
	{
	case SPR_LR:
		return &c->spr_lr;
	case SPR_CTR:
		return &c->spr_ctr;
	case SPR_SRR0:
		return &c->spr_srr0;
	case SPR_SRR1:
		return &c->spr_srr1;
	case SPR_HID2:
		return &c->spr_hid2;
	case SPR_WPAR:
		return &c->spr_wpar;
	}
	if (n >= SPR_GQR0 && n < SPR_GQR0 + 8)
		return &c->spr_gqr[n - SPR_GQR0];
	return &spr[n & 1023];
}

#define IBAT0U (spr[528])
#define IBAT0L (spr[529])
#define IBAT1U (spr[530])
#define IBAT1L (spr[531])
#define IBAT2U (spr[532])
#define IBAT2L (spr[533])
#define IBAT3U (spr[534])
#define IBAT3L (spr[535])
#define DBAT0U (spr[536])
#define DBAT0L (spr[537])
#define DBAT1U (spr[538])
#define DBAT1L (spr[539])
#define DBAT2U (spr[540])
#define DBAT2L (spr[541])
#define DBAT3U (spr[542])
#define DBAT3L (spr[543])

void spr_reset();
