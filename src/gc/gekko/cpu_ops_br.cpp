#include "cpu_ops_br.h"
#include "mtag.h"
#include "gc/cpu_if.h"

//bcx 0 1 0 0 0 0 BO BI BD AA LK
cpu_op(bcx)
{
	//ends the guest block (F_ENDBLK , the other block enders get a cpu_op_table wrapper)
	blk_end();
	//lk updates lr taken or not
	if (ofLK)
		lr = pc + 4;

	if (branch_cond(ofBO, ofBI))
	{
		u32 disp = sx16(ofBD);
		npc = ofAA ? disp : pc + disp;
	}
}

//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
cpu_op(sc)
{
	//srr0 = next instruction
	exc_sc();
}

//bx 0 1 0 0 1 0 LI AA LK
cpu_op(bx)
{
	//ends the guest block (F_ENDBLK , the other block enders get a cpu_op_table wrapper)
	blk_end();
	if (ofLK)
		lr = pc + 4;

	u32 disp = sx(ofLI, 26);
	npc = ofAA ? disp : pc + disp;
}

//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
cpu_op(mcrf)
{
	cr[ofcrfD] = cr[ofcrfS];
}

//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
cpu_op(bclrx)
{
	//ends the guest block (F_ENDBLK , the other block enders get a cpu_op_table wrapper)
	blk_end();
	//target is the old lr
	u32 bo = ofBO;
	u32 target = lr & ~3;
	bool taken = branch_cond(bo, ofBI);
	if (ofLK)
		lr = pc + 4;
	if (taken)
		npc = target;
}

//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
cpu_op(crnor)
{
	u32 D = ofcrbD;
	u32 A = ofcrbA;
	u32 B = ofcrbB;

	cr_bit(D) = 1 - (cr_bit(A) | cr_bit(B));
}

//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
cpu_op(rfi)
{
	if (priv_check())
		return;
	//msr <- srr1 , npc <- srr0 , re checks interrupts if ee goes 1
	exc_rfi();
}

//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
cpu_op(crandc)
{
	u32 D = ofcrbD;
	u32 A = ofcrbA;
	u32 B = ofcrbB;

	cr_bit(D) = cr_bit(A) & (1 - cr_bit(B));
}

//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
cpu_op(crxor)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = cr_bit(A) ^ cr_bit(B);
}

//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
cpu_op(crnand)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = 1 - (cr_bit(A) & cr_bit(B));
}

//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
cpu_op(crand)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = cr_bit(A) & cr_bit(B);
}

//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
cpu_op(creqv)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = 1 - (cr_bit(A) ^ cr_bit(B));
}

//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
cpu_op(crorc)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = cr_bit(A) | (1 - cr_bit(B));
}

//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
cpu_op(cror)
{
	u32 D = ofcrbD;
	u32 B = ofcrbB;
	u32 A = ofcrbA;

	cr_bit(D) = cr_bit(A) | cr_bit(B);
}

//bcctrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 1 0 0 0 0 1 0 0 0 0 LK
cpu_op(bcctrx)
{
	//ends the guest block (F_ENDBLK , the other block enders get a cpu_op_table wrapper)
	blk_end();
	u32 bo = ofBO;
	//bo[2]=0 (decrement ctr) is an invalid form , the 750 has no defined result
	//we raise illegal instruction , like qemu's 750
	if (!(bo & BO_NOCTR))
	{
		cpu_invalid_op("bcctr (ctr decrement form)", op);
		return;
	}
	u32 target = ctr & ~3;
	if (ofLK)
		lr = pc + 4;
	if (branch_cond(bo, ofBI))
		npc = target;
}

//mfcr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0
cpu_op(mfcr)
{
	rd = get_cr();
}

//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
cpu_op(mfmsr)
{
	if (priv_check())
		return;
	rd = msr;
}

//mtcrf 0 1 1 1 1 1 S 0 CRM 0 0 0 1 0 0 1 0 0 0 0 0
cpu_op(mtcrf)
{
	u32 crm = (op >> 12) & 0xFF;
	u32 v = rs;
	if (crm == 0xFF)
	{
		set_cr(v);
		return;
	}
	for (u32 i = 0; i < 8; i++)
	{
		if (crm & (0x80 >> i))
			cr_set_field(i, v >> (28 - i * 4));
	}
}

//mtmsr 0 1 1 1 1 1 S 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 1 0 0
cpu_op(mtmsr)
{
	if (priv_check())
		return;
	//re checks pending interrupts if ee goes 1
	msr_write(rs);
}

//thermal assist unit (750 um) : w/ thrm3.e on a valid thrm1/2 compares its threshold w/ the junction temperature ,
//here always done by the time it is read (tiv) , tin : above the threshold (tid 0) or below it (tid 1) .
//the temperature is a constant , no thermal interrupt (tie) ever
static u32 thrm_read(u32 reg)
{
	u32 v = spr[reg];
	if (!(spr[SPR_THRM3] & THRM3_E) || !(v & THRM_V))
		return v;
	u32 thr = (v & THRM_THR) >> THRM_THR_SHIFT;
	bool tin = (v & THRM_TID) ? GEKKO_TEMP < thr : GEKKO_TEMP > thr;
	return v | THRM_TIV | (tin ? THRM_TIN : 0);
}

//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
cpu_op(mfspr)
{
	u32 reg = ((ofB << 5) | ofA);
	if (SPR_PRIV(reg) && priv_check())
		return;

	u32 v;
	switch (reg)
	{
	case SPR_XER:
		v = get_xer();
		break;

	case SPR_DEC:
		v = dec_read();
		break;

	//tb is mftb's , mfspr 268/269 is allowed too
	case SPR_TBRL:
		v = (u32)tb_read();
		break;
	case SPR_TBRU:
		v = (u32)(tb_read() >> 32);
		break;

	//dma is done at the trigger , queue length reads 0
	case SPR_HID2:
		v = HID2 & ~HID2_DMAQL;
		break;

	//gather pipe address + bne
	case SPR_WPAR:
		v = wpar_read();
		break;

	//user read only views of the perf monitor
	case SPR_UMMCR0:
	case SPR_UPMC1:
	case SPR_UPMC2:
	case SPR_USIA:
	case SPR_UMMCR1:
	case SPR_UPMC3:
	case SPR_UPMC4:
		v = spr[reg + (SPR_MMCR0 - SPR_UMMCR0)];
		break;

	//plain storage
	case SPR_LR:
	case SPR_CTR:
	case SPR_DSISR:
	case SPR_DAR:
	case SPR_SDR1:
	case SPR_SRR0:
	case SPR_SRR1:
	case SPR_SPRG0:
	case SPR_SPRG1:
	case SPR_SPRG2:
	case SPR_SPRG3:
	case SPR_EAR:
	case SPR_PVR:
		SPR_CASE_BATS
		SPR_CASE_GQRS
	case SPR_DMAU:
	case SPR_DMAL:
	case SPR_MMCR0:
	case SPR_PMC1:
	case SPR_PMC2:
	case SPR_SIA:
	case SPR_MMCR1:
	case SPR_PMC3:
	case SPR_PMC4:
	case SPR_HID0:
	case SPR_HID1:
	case SPR_IABR:
	case SPR_DABR:
	case SPR_L2CR:
	case SPR_ICTC:
	case SPR_THRM3:
		v = *spr_ref(reg);
		break;

	case SPR_THRM1:
	case SPR_THRM2:
		v = thrm_read(reg);
		break;

	default:
		cpu_invalid_op("mfspr", op);
		return;
	}
	rd = v;
}

//mftb 0 1 1 1 1 1 D tbr 0 1 0 1 1 1 0 0 1 1 0
cpu_op(mftb)
{
	u32 tbr = ((ofB << 5) | ofA);
	if (tbr == SPR_TBRL)
		rd = (u32)tb_read();
	else if (tbr == SPR_TBRU)
		rd = (u32)(tb_read() >> 32);
	else
		cpu_invalid_op("mftb", op);
}

//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
cpu_op(mtspr)
{
	u32 reg = ((ofB << 5) | ofA);
	if (SPR_PRIV(reg) && priv_check())
		return;

	u32 v = rs;
	//psq type/scale , part of the mode tag
	if (reg >= SPR_GQR0 && reg < SPR_GQR0 + 8)
	{
		GQR(reg - SPR_GQR0) = v;
		mtag_gqr_changed();
		return;
	}
	switch (reg)
	{
	case SPR_XER:
		set_xer(v);
		break;

	//reschedules the dec event , msb 0 -> 1 requests the exception
	case SPR_DEC:
		dec_write(v);
		break;

	case SPR_TBL:
		tb_write_l(v);
		break;
	case SPR_TBU:
		tb_write_u(v);
		break;

	//dmaql is read only
	case SPR_HID2:
		HID2 = v & ~HID2_DMAQL;
		mtag_update();
		break;

	//icfi : flash invalidate the icache , translated code goes too (the bit is kept like before)
	case SPR_HID0:
		HID0 = v;
		if (v & HID0_ICFI)
			cpu_code_flush();
		break;

	case SPR_WPAR:
		wpar_write(v);
		break;

	case SPR_DMAL:
		DMAL = v;
		if (v & DMAL_T)
			l2_dma_trigger();
		break;

	//read only , writes are dropped
	case SPR_PVR:
	case SPR_HID1:
		break;

	//plain storage , bats/sdr1 are not used for translation (fixed mapping)
	case SPR_LR:
	case SPR_CTR:
	case SPR_DSISR:
	case SPR_DAR:
	case SPR_SDR1:
	case SPR_SRR0:
	case SPR_SRR1:
	case SPR_SPRG0:
	case SPR_SPRG1:
	case SPR_SPRG2:
	case SPR_SPRG3:
	case SPR_EAR:
		SPR_CASE_BATS
	case SPR_DMAU:
	case SPR_MMCR0:
	case SPR_PMC1:
	case SPR_PMC2:
	case SPR_SIA:
	case SPR_MMCR1:
	case SPR_PMC3:
	case SPR_PMC4:
	case SPR_IABR:
	case SPR_DABR:
	case SPR_L2CR:
	case SPR_ICTC:
	case SPR_THRM3:
		*spr_ref(reg) = v;
		break;

	//tin/tiv are the tau's
	case SPR_THRM1:
	case SPR_THRM2:
		spr[reg] = v & ~(THRM_TIN | THRM_TIV);
		break;

	//mftb numbers , user perf views , unknown
	default:
		cpu_invalid_op("mtspr", op);
		return;
	}
}

//mcrxr 0 1 1 1 1 1 crfD 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0
cpu_op(mcrxr)
{
	u32 D = ofcrfD;
	cr[D].bit0 = xer.so;
	cr[D].bit1 = xer.ov;
	cr[D].bit2 = xer.ca;
	cr[D].bit3 = 0;
	xer.so = 0;
	xer.ov = 0;
	xer.ca = 0;
}
