#include "cpu_ops.h"
#include "regs.h"
#include "gc\mem\mem.h"

#define cpu_op(opname) void fastcall cpu_opcode_##opname(u32 op)
#define opcd(opname) cpu_opcode_##opname


//complex ehh ?
#define OPCODE_FIELD(bit,sz) ((op>>(31-(bit+sz-1))) & ((1<<sz)-1))

//opcode fields
#define ofA ( OPCODE_FIELD(11,5) )
#define ofB ( OPCODE_FIELD(16,5) )
#define ofD ( OPCODE_FIELD(6,5) )
#define ofS ofD
#define ofSIMM16 ( OPCODE_FIELD(16,16) )
#define ofUIMM16 ( OPCODE_FIELD(16,16) )

#define ofLI ( OPCODE_FIELD(6,24)<<2 )


#define simm16 ((s16)op)
#define uimm16 ((u16)op)

#define ra  (gpr[ofA])
#define ra0 (ofA==0?0:ra)
#define rd  (gpr[ofD])
#define rs  (gpr[ofS])

#define rmem32ubi(to,rbase,s_offset) to=ReadMem32((rbase)+(s_offset))
#define wmem32u(rbase,data)			    WriteMem32(rbase,data)
#define wmem32ubi(rbase,s_offset,data) WriteMem32((rbase)+(s_offset),data)

#define sx(X,n)					((s32)((X) << (32 - (n))) >> (32 - (n)))
#define sx8(x)					((u32)(s32)(s8)(u8) x)
#define sx16(x)					((u32)(s32)(s16)(u16) x)

#define zx8(x)					((u32)(u8) x)
#define zx16(x)					((u32)(u16) x)

#define d simm16

extern bool b_cpu_run;
void i_nimp(char* text,u32 op)
{
	printf("%s : 0x%X @ 0x%X not implemented\n",text,op,pc);
	log("press any key to continue");
	getchar();
	//b_cpu_run=false;
}

cpu_op(i_nimp)
{
	i_nimp("Unkwon opcode",op);
	log("");
}



//twi 0 0 0 0 1 1 TO A SIMM
cpu_op(twi)
{
	i_nimp("twi", op);
}

//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(ps_cmpu0)
{
	i_nimp("ps_cmpu0", op);
}

//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
cpu_op(psq_lx)
{
	i_nimp("psq_lx", op);
}

//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
cpu_op(psq_stx)
{
	i_nimp("psq_stx", op);
}

//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
cpu_op(ps_sum0)
{
	i_nimp("ps_sum0", op);
}

//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
cpu_op(ps_sum1)
{
	i_nimp("ps_sum1", op);
}

//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
cpu_op(ps_muls0)
{
	i_nimp("ps_muls0", op);
}

//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
cpu_op(ps_muls1)
{
	i_nimp("ps_muls1", op);
}

//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
cpu_op(ps_madds0)
{
	i_nimp("ps_madds0", op);
}

//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
cpu_op(ps_madds1)
{
	i_nimp("ps_madds1", op);
}

//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(ps_div)
{
	i_nimp("ps_div", op);
}

//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(ps_sub)
{
	i_nimp("ps_sub", op);
}

//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
cpu_op(ps_add)
{
	i_nimp("ps_add", op);
}

//ps_sel 0 0 0 1 0 0 D A B C 1 0 1 1 1 Rc
cpu_op(ps_sel)
{
	i_nimp("ps_sel", op);
}

//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
cpu_op(ps_res)
{
	i_nimp("ps_res", op);
}

//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
cpu_op(ps_mul)
{
	i_nimp("ps_mul", op);
}

//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
cpu_op(ps_rsqrte)
{
	i_nimp("ps_rsqrte", op);
}

//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
cpu_op(ps_msub)
{
	i_nimp("ps_msub", op);
}

//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
cpu_op(ps_madd)
{
	i_nimp("ps_madd", op);
}

//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
cpu_op(ps_nmsub)
{
	i_nimp("ps_nmsub", op);
}

//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
cpu_op(ps_nmadd)
{
	i_nimp("ps_nmadd", op);
}

//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(ps_cmpo0)
{
	i_nimp("ps_cmpo0", op);
}

//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
cpu_op(psq_lux)
{
	i_nimp("psq_lux", op);
}

//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
cpu_op(psq_stux)
{
	i_nimp("psq_stux", op);
}

//ps_neg 0 0 0 1 0 0 D 00000 B 0 0 0 0 1 0 1 0 0 0 Rc
cpu_op(ps_neg)
{
	i_nimp("ps_neg", op);
}

//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
cpu_op(ps_cmpu1)
{
	i_nimp("ps_cmpu1", op);
}

//ps_mr 0 0 0 1 0 0 D 00000 B 0 0 0 1 0 0 1 0 0 0 Rc
cpu_op(ps_mr)
{
	i_nimp("ps_mr", op);
}

//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
cpu_op(ps_cmpo1)
{
	i_nimp("ps_cmpo1", op);
}

//ps_nabs 0 0 0 1 0 0 D 00000 B 0 0 1 0 0 0 1 0 0 0 Rc
cpu_op(ps_nabs)
{
	i_nimp("ps_nabs", op);
}

//ps_abs 0 0 0 1 0 0 D 00000 B 0 1 0 0 0 0 1 0 0 0 Rc
cpu_op(ps_abs)
{
	i_nimp("ps_abs", op);
}

//ps_merge00 0 0 0 1 0 0 D A B 1 0 0 0 0 1 0 0 0 0 Rc
cpu_op(ps_merge00)
{
	i_nimp("ps_merge00", op);
}

//ps_merge01 0 0 0 1 0 0 D A B 1 0 0 0 1 1 0 0 0 0 Rc
cpu_op(ps_merge01)
{
	i_nimp("ps_merge01", op);
}

//ps_merge10 0 0 0 1 0 0 D A B 1 0 0 1 0 1 0 1 0 1 Rc
cpu_op(ps_merge10)
{
	i_nimp("ps_merge10", op);
}

//ps_merge11 0 0 0 1 0 0 D A B 1 0 0 1 1 1 0 0 0 0 Rc
cpu_op(ps_merge11)
{
	i_nimp("ps_merge11", op);
}

//dcbz_l 0 0 0 1 0 0 00000 A B 1 1 1 1 1 1 0 1 1 0 0
cpu_op(dcbz_l)
{
	i_nimp("dcbz_l", op);
}

//mulli 0 0 0 1 1 1 D A SIMM
cpu_op(mulli)
{
	i_nimp("mulli", op);
}

//subfic 0 0 1 0 0 0 D A SIMM
cpu_op(subfic)
{
	i_nimp("subfic", op);
}

//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
cpu_op(cmpli)
{
	i_nimp("cmpli", op);
}

//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
cpu_op(cmpi)
{
	i_nimp("cmpi", op);
}

//addic 0 0 1 1 0 0 D A SIMM
cpu_op(addic)
{
	i_nimp("addic", op);
}

//addic. 0 0 1 1 0 1 D A SIMM
cpu_op(addic_dot)
{
	i_nimp("addic.", op);
}

//addi 0 0 1 1 1 0 D A SIMM
cpu_op(addi)
{
	//i_nimp("addi", op);
	//todo : check this
	rd=ra+simm16;
}

//addis 0 0 1 1 1 1 D A SIMM
cpu_op(addis)
{
	//TODO : check
	rd=ra0+(simm16<<16);
}

//bcx 0 1 0 0 0 0 BO BI BD AA LK
cpu_op(bcx)
{
	i_nimp("bcx", op);
}

//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
cpu_op(sc)
{
	i_nimp("sc", op);
}

//bx 0 1 0 0 1 0 LI AA LK
cpu_op(bx)
{
	//TODO : Check this
	//i_nimp("bx", op);
	if (op & 1)
	{
		lr=pc+4;
	}
	if ((op & 2)==0)
	{
		pc += sx(ofLI, 26) - 4;
	}
	else
	{
		pc += sx(ofLI, 26) - 4;
	}
}

//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
cpu_op(mcrf)
{
	i_nimp("mcrf", op);
}

//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
cpu_op(bclrx)
{
	i_nimp("bclrx", op);
}

//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
cpu_op(crnor)
{
	i_nimp("crnor", op);
}

//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
cpu_op(rfi)
{
	i_nimp("rfi", op);
}

//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
cpu_op(crandc)
{
	i_nimp("crandc", op);
}

//isync 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 1 0 0
cpu_op(isync)
{
	i_nimp("isync", op);
}

//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
cpu_op(crxor)
{
	i_nimp("crxor", op);
}

//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
cpu_op(crnand)
{
	i_nimp("crnand", op);
}

//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
cpu_op(crand)
{
	i_nimp("crand", op);
}

//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
cpu_op(creqv)
{
	i_nimp("creqv", op);
}

//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
cpu_op(crorc)
{
	i_nimp("crorc", op);
}

//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
cpu_op(cror)
{
	i_nimp("cror", op);
}

//bcctrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 1 0 0 0 0 1 0 0 0 0 LK
cpu_op(bcctrx)
{
	i_nimp("bcctrx", op);
}

//rlwimix 0 1 0 1 0 0 S A SH MB ME Rc
cpu_op(rlwimix)
{
	i_nimp("rlwimix", op);
}

//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
cpu_op(rlwinmx)
{
	i_nimp("rlwinmx", op);
}

//rlwnmx 0 1 0 1 1 1 S A B MB ME Rc
cpu_op(rlwnmx)
{
	i_nimp("rlwnmx", op);
}

//ori 0 1 1 0 0 0 S A UIMM
cpu_op(ori)
{
	//i_nimp("ori", op);
	//TODO : check
	ra = rs | uimm16;
}

//oris 0 1 1 0 0 1 S A UIMM
cpu_op(oris)
{
	//TODO : check
	//i_nimp("oris", op);
	ra = rs | ( uimm16 << 16 );
}

//xori 0 1 1 0 1 0 S A UIMM
cpu_op(xori)
{
	i_nimp("xori", op);
}

//xoris 0 1 1 0 1 1 S A UIMM
cpu_op(xoris)
{
	i_nimp("xoris", op);
}

//andi. 0 1 1 1 0 0 S A UIMM
cpu_op(andi_dot)
{
	i_nimp("andi.", op);
}

//andis. 0 1 1 1 0 1 S A UIMM
cpu_op(andis_dot)
{
	i_nimp("andis.", op);
}

//cmp 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(cmp)
{
	i_nimp("cmp", op);
}

//tw 0 1 1 1 1 1 TO A B 0 0 0 0 0 0 0 1 0 0 0
cpu_op(tw)
{
	i_nimp("tw", op);
}

//subfcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 0 0 Rc
cpu_op(subfcx)
{
	i_nimp("subfcx", op);
}

//addcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 1 0 Rc
cpu_op(addcx)
{
	i_nimp("addcx", op);
}

//mulhwux 0 1 1 1 1 1 D A B 0 0 0 0 0 0 1 0 1 1 Rc
cpu_op(mulhwux)
{
	i_nimp("mulhwux", op);
}

//mfcr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0
cpu_op(mfcr)
{
	i_nimp("mfcr", op);
}

//lwarx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 0
cpu_op(lwarx)
{
	i_nimp("lwarx", op);
}

//lwzx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 1 1 0
cpu_op(lwzx)
{
	i_nimp("lwzx", op);
}

//slwx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 0 0 0 Rc
cpu_op(slwx)
{
	i_nimp("slwx", op);
}

//cntlzwx 0 1 1 1 1 1 S A 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 Rc
cpu_op(cntlzwx)
{
	i_nimp("cntlzwx", op);
}

//andx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 1 0 0 Rc
cpu_op(andx)
{
	i_nimp("andx", op);
}

//cmpl 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(cmpl)
{
	i_nimp("cmpl", op);
}

//subfx 0 1 1 1 1 1 D A B OE 0 0 0 1 0 1 0 0 0 Rc
cpu_op(subfx)
{
	i_nimp("subfx", op);
}

//dcbst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 0 1 1 0 1 1 0 0
cpu_op(dcbst)
{
	i_nimp("dcbst", op);
}

//lwzux 0 1 1 1 1 1 D A B 0 0 0 0 1 1 0 1 1 1 0
cpu_op(lwzux)
{
	i_nimp("lwzux", op);
}

//andcx 0 1 1 1 1 1 S A B 0 0 0 0 1 1 1 1 0 0 Rc
cpu_op(andcx)
{
	i_nimp("andcx", op);
}

//mulhwx 0 1 1 1 1 1 D A B 0 0 0 1 0 0 1 0 1 1 Rc
cpu_op(mulhwx)
{
	i_nimp("mulhwx", op);
}

//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
cpu_op(mfmsr)
{
	i_nimp("mfmsr", op);
}

//dcbf 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 1 0 1 0 1 1 0 0
cpu_op(dcbf)
{
	i_nimp("dcbf", op);
}

//lbzx 0 1 1 1 1 1 D A B 0 0 0 1 0 1 0 1 1 1 0
cpu_op(lbzx)
{
	i_nimp("lbzx", op);
}

//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
cpu_op(negx)
{
	i_nimp("negx", op);
}

//lbzux 0 1 1 1 1 1 D A B 0 0 0 1 1 1 0 1 1 1 0
cpu_op(lbzux)
{
	i_nimp("lbzux", op);
}

//norx 0 1 1 1 1 1 S A B 0 0 0 1 1 1 1 1 0 0 Rc
cpu_op(norx)
{
	i_nimp("norx", op);
}

//subfex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 0 0 Rc
cpu_op(subfex)
{
	i_nimp("subfex", op);
}

//addex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 1 0 Rc
cpu_op(addex)
{
	i_nimp("addex", op);
}

//mtcrf 0 1 1 1 1 1 S 0 CRM 0 0 0 1 0 0 1 0 0 0 0 0
cpu_op(mtcrf)
{
	i_nimp("mtcrf", op);
}

//mtmsr 0 1 1 1 1 1 S 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 1 0 0
cpu_op(mtmsr)
{
	i_nimp("mtmsr", op);
}

//stwcx. 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 0 1
cpu_op(stwcx_dot)
{
	i_nimp("stwcx.", op);
}

//stwx 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 1 0
cpu_op(stwx)
{
	i_nimp("stwx", op);
}

//stwux 0 1 1 1 1 1 S A B 0 0 1 0 1 1 0 1 1 1 0
cpu_op(stwux)
{
	i_nimp("stwux", op);
}

//subfzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 0 0 Rc
cpu_op(subfzex)
{
	i_nimp("subfzex", op);
}

//addzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 1 0 Rc
cpu_op(addzex)
{
	i_nimp("addzex", op);
}

//mtsr 0 1 1 1 1 1 S 0 SR 0 0 0 0 0 0 0 1 1 0 1 0 0 1 0 0
cpu_op(mtsr)
{
	i_nimp("mtsr", op);
}

//stbx 0 1 1 1 1 1 S A B 0 0 1 1 0 1 0 1 1 1 0
cpu_op(stbx)
{
	i_nimp("stbx", op);
}

//subfmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 0 0 Rc
cpu_op(subfmex)
{
	i_nimp("subfmex", op);
}

//addmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 1 0 Rc
cpu_op(addmex)
{
	i_nimp("addmex", op);
}

//mullwx 0 1 1 1 1 1 D A B OE 0 1 1 1 0 1 0 1 1 Rc
cpu_op(mullwx)
{
	i_nimp("mullwx", op);
}

//mtsrin 0 1 1 1 1 1 S 0 0 0 0 0 B 0 0 1 1 1 1 0 0 1 0 0
cpu_op(mtsrin)
{
	i_nimp("mtsrin", op);
}

//dcbtst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 1 1 1 1 0 1 1 0 0
cpu_op(dcbtst)
{
	i_nimp("dcbtst", op);
}

//stbux 0 1 1 1 1 1 S A B 0 0 1 1 1 1 0 1 1 1 0
cpu_op(stbux)
{
	i_nimp("stbux", op);
}

//addx 0 1 1 1 1 1 D A B OE 1 0 0 0 0 1 0 1 0 Rc
cpu_op(addx)
{
	i_nimp("addx", op);
}

//dcbt 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 0 0 0 1 0 1 1 0 0
cpu_op(dcbt)
{
	i_nimp("dcbt", op);
}

//lhzx 0 1 1 1 1 1 D A B 0 1 0 0 0 1 0 1 1 1 0
cpu_op(lhzx)
{
	i_nimp("lhzx", op);
}

//eqvx 0 1 1 1 1 1 S A B 0 1 0 0 0 1 1 1 0 0 Rc
cpu_op(eqvx)
{
	i_nimp("eqvx", op);
}

//tlbie 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 B 0 1 0 0 1 1 0 0 1 0 0
cpu_op(tlbie)
{
	i_nimp("tlbie", op);
}

//eciwx 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 0 0
cpu_op(eciwx)
{
	i_nimp("eciwx", op);
}

//lhzux 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 1 0
cpu_op(lhzux)
{
	i_nimp("lhzux", op);
}

//xorx 0 1 1 1 1 1 S A B 0 1 0 0 1 1 1 1 0 0 Rc
cpu_op(xorx)
{
	i_nimp("xorx", op);
}

//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
cpu_op(mfspr)
{
	log("Not implemented");
	//i_nimp("mfspr", op);
}

//lhax 0 1 1 1 1 1 D A B 0 1 0 1 0 1 0 1 1 1 0
cpu_op(lhax)
{
	i_nimp("lhax", op);
}

//mftb 0 1 1 1 1 1 D tbr 0 1 0 1 1 1 0 0 1 1 0
cpu_op(mftb)
{
	i_nimp("mftb", op);
}

//lhaux 0 1 1 1 1 1 D A B 0 1 0 1 1 1 0 1 1 1 0
cpu_op(lhaux)
{
	i_nimp("lhaux", op);
}

//sthx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 0 1 1 1 0
cpu_op(sthx)
{
	i_nimp("sthx", op);
}

//orcx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 1 1 0 0 Rc
cpu_op(orcx)
{
	i_nimp("orcx", op);
}

//ecowx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 0 0
cpu_op(ecowx)
{
	i_nimp("ecowx", op);
}

//sthux 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 1 0
cpu_op(sthux)
{
	i_nimp("sthux", op);
}

//orx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 1 1 0 0 Rc
cpu_op(orx)
{
	i_nimp("orx", op);
}

//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
cpu_op(divwux)
{
	i_nimp("divwux", op);
}

//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
cpu_op(mtspr)
{
	//i_nimp("mtspr", op);
	log("Not Implemented");
}

//dcbi 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 1 1 0 1 0 1 1 0 0
cpu_op(dcbi)
{
	i_nimp("dcbi", op);
}

//nandx 0 1 1 1 1 1 S A B 0 1 1 1 0 1 1 1 0 0 Rc
cpu_op(nandx)
{
	i_nimp("nandx", op);
}

//divwx 0 1 1 1 1 1 D A B OE 1 1 1 1 0 1 0 1 1 Rc
cpu_op(divwx)
{
	i_nimp("divwx", op);
}

//mcrxr 0 1 1 1 1 1 crfD 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0
cpu_op(mcrxr)
{
	i_nimp("mcrxr", op);
}

//lswx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 0 1 0
cpu_op(lswx)
{
	i_nimp("lswx", op);
}

//lwbrx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 0 0
cpu_op(lwbrx)
{
	i_nimp("lwbrx", op);
}

//lfsx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 1 0
cpu_op(lfsx)
{
	i_nimp("lfsx", op);
}

//srwx 0 1 1 1 1 1 S A B 1 0 0 0 0 1 1 0 0 0 Rc
cpu_op(srwx)
{
	i_nimp("srwx", op);
}

//tlbsync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 1 1 0 0
cpu_op(tlbsync)
{
	i_nimp("tlbsync", op);
}

//lfsux 0 1 1 1 1 1 D A B 1 0 0 0 1 1 0 1 1 1 0
cpu_op(lfsux)
{
	i_nimp("lfsux", op);
}

//mfsr 0 1 1 1 1 1 D 0 SR 0 0 0 0 0 1 0 0 1 0 1 0 0 1 1 0
cpu_op(mfsr)
{
	i_nimp("mfsr", op);
}

//lswi 0 1 1 1 1 1 D A NB 1 0 0 1 0 1 0 1 0 1 0
cpu_op(lswi)
{
	i_nimp("lswi", op);
}

//sync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 0 1 1 0 0
cpu_op(sync)
{
	//TODO : Check this
	//i_nimp("sync", op);
}

//lfdx 0 1 1 1 1 1 D A B 1 0 0 1 0 1 0 1 1 1 0
cpu_op(lfdx)
{
	i_nimp("lfdx", op);
}

//lfdux 0 1 1 1 1 1 D A B 1 0 0 1 1 1 0 1 1 1 0
cpu_op(lfdux)
{
	i_nimp("lfdux", op);
}

//mfsrin 0 1 1 1 1 1 D 0 0 0 0 0 B 1 0 1 0 0 1 0 0 1 1 0
cpu_op(mfsrin)
{
	i_nimp("mfsrin", op);
}

//stswx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 0 1 0
cpu_op(stswx)
{
	i_nimp("stswx", op);
}

//stwbrx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 0 0
cpu_op(stwbrx)
{
	i_nimp("stwbrx", op);
}

//stfsx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 1 0
cpu_op(stfsx)
{
	i_nimp("stfsx", op);
}

//stfsux 0 1 1 1 1 1 S A B 1 0 1 0 1 1 0 1 1 1 0
cpu_op(stfsux)
{
	i_nimp("stfsux", op);
}

//stswi 0 1 1 1 1 1 S A NB 1 0 1 1 0 1 0 1 0 1 0
cpu_op(stswi)
{
	i_nimp("stswi", op);
}

//stfdx 0 1 1 1 1 1 S A B 1 0 1 1 0 1 0 1 1 1 0
cpu_op(stfdx)
{
	i_nimp("stfdx", op);
}

//stfdux 0 1 1 1 1 1 S A B 1 0 1 1 1 1 0 1 1 1 0
cpu_op(stfdux)
{
	i_nimp("stfdux", op);
}

//lhbrx 0 1 1 1 1 1 D A B 1 1 0 0 0 1 0 1 1 0 0
cpu_op(lhbrx)
{
	i_nimp("lhbrx", op);
}

//srawx 0 1 1 1 1 1 S A B 1 1 0 0 0 1 1 0 0 0 Rc
cpu_op(srawx)
{
	i_nimp("srawx", op);
}

//srawix 0 1 1 1 1 1 S A SH 1 1 0 0 1 1 1 0 0 0 Rc
cpu_op(srawix)
{
	i_nimp("srawix", op);
}

//eieio 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 1 0 1 1 0 0
cpu_op(eieio)
{
	i_nimp("eieio", op);
}

//sthbrx 0 1 1 1 1 1 S A B 1 1 1 0 0 1 0 1 1 0 0
cpu_op(sthbrx)
{
	i_nimp("sthbrx", op);
}

//extshx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 0 1 1 0 1 0 Rc
cpu_op(extshx)
{
	i_nimp("extshx", op);
}

//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
cpu_op(extsbx)
{
	i_nimp("extsbx", op);
}

//icbi 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 0 1 0 1 1 0 0
cpu_op(icbi)
{
	i_nimp("icbi", op);
}

//stfiwx 0 1 1 1 1 1 S A B 1 1 1 1 0 1 0 1 1 1 0
cpu_op(stfiwx)
{
	i_nimp("stfiwx", op);
}

//dcbz 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 1 1 0 1 1 0 0
cpu_op(dcbz)
{
	i_nimp("dcbz", op);
}

//lwz 1 0 0 0 0 0 D A d
cpu_op(lwz)
{
	//TODO : check
	//i_nimp("lwz", op);
	rmem32ubi(rd,ra0,simm16);
}

//lwzu 1 0 0 0 0 1 D A d
cpu_op(lwzu)
{
	i_nimp("lwzu", op);
}

//lbz 1 0 0 0 1 0 D A d
cpu_op(lbz)
{
	i_nimp("lbz", op);
}

//lbzu 1 0 0 0 1 1 D A d
cpu_op(lbzu)
{
	i_nimp("lbzu", op);
}

//stw 1 0 0 1 0 0 S A d
cpu_op(stw)
{
	//i_nimp("stw", op);
	//TODO : check
	wmem32ubi(ra,d,rs);
}

//stwu 1 0 0 1 0 1 S A d
cpu_op(stwu)
{
	//TODO : Check This
	//i_nimp("stwu", op);
	u32 va = ra + d;
	wmem32u( va, rs );
	ra = va;
}

//stb 1 0 0 1 1 0 S A d
cpu_op(stb)
{
	i_nimp("stb", op);
}

//stbu 1 0 0 1 1 1 S A d
cpu_op(stbu)
{
	i_nimp("stbu", op);
}

//lhz 1 0 1 0 0 0 D A d
cpu_op(lhz)
{
	i_nimp("lhz", op);
}

//lhzu 1 0 1 0 0 1 D A d
cpu_op(lhzu)
{
	i_nimp("lhzu", op);
}

//lha 1 0 1 0 1 0 D A d
cpu_op(lha)
{
	i_nimp("lha", op);
}

//lhau 1 0 1 0 1 1 D A d
cpu_op(lhau)
{
	i_nimp("lhau", op);
}

//sth 1 0 1 1 0 0 S A d
cpu_op(sth)
{
	i_nimp("sth", op);
}

//sthu 1 0 1 1 0 1 S A d
cpu_op(sthu)
{
	i_nimp("sthu", op);
}

//lmw 1 0 1 1 1 0 D A d
cpu_op(lmw)
{
	i_nimp("lmw", op);
}

//stmw 1 0 1 1 1 1 S A d
cpu_op(stmw)
{
	i_nimp("stmw", op);
}

//lfs 1 1 0 0 0 0 D A d
cpu_op(lfs)
{
	i_nimp("lfs", op);
}

//lfsu 1 1 0 0 0 1 D A d
cpu_op(lfsu)
{
	i_nimp("lfsu", op);
}

//lfd 1 1 0 0 1 0 D A d
cpu_op(lfd)
{
	i_nimp("lfd", op);
}

//lfdu 1 1 0 0 1 1 D A d
cpu_op(lfdu)
{
	i_nimp("lfdu", op);
}

//stfs 1 1 0 1 0 0 S A d
cpu_op(stfs)
{
	i_nimp("stfs", op);
}

//stfsu 1 1 0 1 0 1 S A d
cpu_op(stfsu)
{
	i_nimp("stfsu", op);
}

//stfd 1 1 0 1 1 0 S A d
cpu_op(stfd)
{
	i_nimp("stfd", op);
}

//stfdu 1 1 0 1 1 1 S A d
cpu_op(stfdu)
{
	i_nimp("stfdu", op);
}

//psq_l 1 1 1 0 0 0 D A w i d12
cpu_op(psq_l)
{
	i_nimp("psq_l", op);
}

//psq_lu 1 1 1 0 0 1 D A w i d12
cpu_op(psq_lu)
{
	i_nimp("psq_lu", op);
}

//fdivsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(fdivsx)
{
	i_nimp("fdivsx", op);
}

//fsubsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(fsubsx)
{
	i_nimp("fsubsx", op);
}

//faddsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
cpu_op(faddsx)
{
	i_nimp("faddsx", op);
}

//fresx 1 1 1 0 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 0 0 Rc
cpu_op(fresx)
{
	i_nimp("fresx", op);
}

//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
cpu_op(fmulsx)
{
	i_nimp("fmulsx", op);
}

//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubsx)
{
	i_nimp("fmsubsx", op);
}

//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddsx)
{
	i_nimp("fmaddsx", op);
}

//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubsx)
{
	i_nimp("fnmsubsx", op);
}

//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddsx)
{
	i_nimp("fnmaddsx", op);
}

//psq_st 1 1 1 1 0 0 S A w i d12
cpu_op(psq_st)
{
	i_nimp("psq_st", op);
}

//psq_stu 1 1 1 1 0 1 S A w i d12
cpu_op(psq_stu)
{
	i_nimp("psq_stu", op);
}

//fcmpu 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(fcmpu)
{
	i_nimp("fcmpu", op);
}

//frspx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 0 0 Rc
cpu_op(frspx)
{
	i_nimp("frspx", op);
}

//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
cpu_op(fctiwx)
{
	i_nimp("fctiwx", op);
}

//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
cpu_op(fctiwzx)
{
	i_nimp("fctiwzx", op);
}

//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(fdivx)
{
	i_nimp("fdivx", op);
}

//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(fsubx)
{
	i_nimp("fsubx", op);
}

//faddx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
cpu_op(faddx)
{
	i_nimp("faddx", op);
}

//fselx 1 1 1 1 1 1 D A B C 1 0 1 1 1 Rc
cpu_op(fselx)
{
	i_nimp("fselx", op);
}

//fmulx 1 1 1 1 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
cpu_op(fmulx)
{
	i_nimp("fmulx", op);
}

//frsqrtex 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 1 0 Rc
cpu_op(frsqrtex)
{
	i_nimp("frsqrtex", op);
}

//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
cpu_op(fmsubx)
{
	i_nimp("fmsubx", op);
}

//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddx)
{
	i_nimp("fmaddx", op);
}

//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
cpu_op(fnmsubx)
{
	i_nimp("fnmsubx", op);
}

//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
cpu_op(fnmaddx)
{
	i_nimp("fnmaddx", op);
}

//fcmpo 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(fcmpo)
{
	i_nimp("fcmpo", op);
}

//mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
cpu_op(mtfsb1x)
{
	i_nimp("mtfsb1x", op);
}

//fnegx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 1 0 1 0 0 0 Rc
cpu_op(fnegx)
{
	i_nimp("fnegx", op);
}

//mcrfs 1 1 1 1 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0
cpu_op(mcrfs)
{
	i_nimp("mcrfs", op);
}

//mtfsb0x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 Rc
cpu_op(mtfsb0x)
{
	i_nimp("mtfsb0x", op);
}

//fmrx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 1 0 0 1 0 0 0 Rc
cpu_op(fmrx)
{
	i_nimp("fmrx", op);
}

//mtfsfix 1 1 1 1 1 1 crfD 0 0 0 0 0 0 0 IMM 0 0 0 1 0 0 0 0 1 1 0 Rc
cpu_op(mtfsfix)
{
	i_nimp("mtfsfix", op);
}

//fnabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 1 0 0 0 1 0 0 0 Rc
cpu_op(fnabsx)
{
	i_nimp("fnabsx", op);
}

//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
cpu_op(fabsx)
{
	i_nimp("fabsx", op);
}

//mffsx 1 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 0 1 1 1 Rc
cpu_op(mffsx)
{
	i_nimp("mffsx", op);
}

//mtfsfx 1 1 1 1 1 1 0 FM 0 B 1 0 1 1 0 0 0 1 1 1 Rc
cpu_op(mtfsfx)
{
	i_nimp("mtfsfx", op);
}

#include "cpu_opcode_decoder.h"