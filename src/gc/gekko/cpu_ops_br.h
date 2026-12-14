#pragma once
//branches , cr ops , mfcr/mtcrf/mcrxr , spr/msr/tb , sc , rfi (cpu_ops_br.cpp)
#include "cpu_ops_common.h"
#include "timer.h"
#include "cpu_ops_ls.h"

//bo bits (bo[0] is 0x10)
#define BO_NOCOND 0x10	//ignore the cr bit
#define BO_TRUE 0x08	//branch if the cr bit is 1
#define BO_NOCTR 0x04	//don't decrement/test ctr
#define BO_CTRZ 0x02	//branch if the decremented ctr is 0
//0x01 (and the z bits) are prediction hints , ignored

//bc/bclr : ctr is decremented whenever bo[2]=0 , taken or not
INLINE bool branch_cond(u32 bo, u32 bi)
{
	bool ok = true;
	if (!(bo & BO_NOCTR))
	{
		ctr--;
		ok = (ctr == 0) == ((bo & BO_CTRZ) != 0);
	}
	if (!(bo & BO_NOCOND))
		ok = ok && (cr_bit(bi) == ((bo >> 3) & 1));
	return ok;
}

//spr numbers w/ bit 4 set (spr[0] of the split field) are supervisor only
#define SPR_PRIV(n) ((n) & 0x10)

//switch case lists , ibat0u..dbat3l (528-543) , gqr0-7 (912-919)
#define SPR_CASE_BATS \
	case SPR_IBAT0U + 0: \
	case SPR_IBAT0U + 1: \
	case SPR_IBAT0U + 2: \
	case SPR_IBAT0U + 3: \
	case SPR_IBAT0U + 4: \
	case SPR_IBAT0U + 5: \
	case SPR_IBAT0U + 6: \
	case SPR_IBAT0U + 7: \
	case SPR_DBAT0U + 0: \
	case SPR_DBAT0U + 1: \
	case SPR_DBAT0U + 2: \
	case SPR_DBAT0U + 3: \
	case SPR_DBAT0U + 4: \
	case SPR_DBAT0U + 5: \
	case SPR_DBAT0U + 6: \
	case SPR_DBAT0U + 7:
#define SPR_CASE_GQRS \
	case SPR_GQR0 + 0: \
	case SPR_GQR0 + 1: \
	case SPR_GQR0 + 2: \
	case SPR_GQR0 + 3: \
	case SPR_GQR0 + 4: \
	case SPR_GQR0 + 5: \
	case SPR_GQR0 + 6: \
	case SPR_GQR0 + 7:
