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


#define simm16 ((s16)op)
#define uimm16 ((u16)op)

#define ra  (gpr[ofA])
#define ra0 (ofA==0?0:ra)
#define rd  (gpr[ofD])
#define rs  (gpr[ofS])

#define rmem32ubi(to,rbase,s_offset) to=ReadMem32((rbase)+(s_offset))

extern bool b_cpu_run;
cpu_op(i_nimp)
{
	printf("Opcode 0x%X @ 0x%X not implemented",op,pc);
	log("");
	b_cpu_run=false;
}
void i_nimp(char* text,u32 op)
{
	printf("%s : 0x%X @ 0x%X not implemented\n",text,op,pc);
	b_cpu_run=false;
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
	i_nimp("addi", op);
}

//addis 0 0 1 1 1 1 D A SIMM
cpu_op(addis)
{
	i_nimp("addis", op);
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
	i_nimp("bx", op);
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
	i_nimp("ori", op);
}

//oris 0 1 1 0 0 1 S A UIMM
cpu_op(oris)
{
	i_nimp("oris", op);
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
	i_nimp("mfspr", op);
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
	i_nimp("mtspr", op);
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
	i_nimp("sync", op);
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
	i_nimp("lwz", op);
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
	i_nimp("stw", op);
}

//stwu 1 0 0 1 0 1 S A d
cpu_op(stwu)
{
	i_nimp("stwu", op);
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

//Generated by nullGC Opcode Helper/Verifyer v 1.0.0

opcode_handlerFP* opPtr[64];

#define make_key(used_fields)    (  (0x3FFFFFF-(used_fields))  )
#define make_mask(used_fields)   (  0xFFFFFFFF - (used_fields) )



#define op 0xFFFFFFFF
cpu_opcode_entry cpu_opcode_list[] = 
{
   //bo    ,handler                ,mask          ,key           ,dissasm                			// original opcode
	{3     ,opcd(twi)              ,0x00000000    ,0x00000000    ,"twi"                },			//twi 0 0 0 0 1 1 TO A SIMM
	{4     ,opcd(ps_cmpu0)         ,0x006007ff    ,0x00000000    ,"ps_cmpu0"           },			//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	{4     ,opcd(psq_lx)           ,0x0000007f    ,0x0000000c    ,"psq_lx"             },			//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
	{4     ,opcd(psq_stx)          ,0x0000007f    ,0x0000000e    ,"psq_stx"            },			//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
	{4     ,opcd(ps_sum0)          ,0x0000003e    ,0x00000014    ,"ps_sum0"            },			//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
	{4     ,opcd(ps_sum1)          ,0x0000003e    ,0x00000016    ,"ps_sum1"            },			//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
	{4     ,opcd(ps_muls0)         ,0x0000f83e    ,0x00000018    ,"ps_muls0"           },			//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
	{4     ,opcd(ps_muls1)         ,0x0000f83e    ,0x0000001a    ,"ps_muls1"           },			//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
	{4     ,opcd(ps_madds0)        ,0x0000003e    ,0x0000001c    ,"ps_madds0"          },			//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
	{4     ,opcd(ps_madds1)        ,0x0000003e    ,0x0000001e    ,"ps_madds1"          },			//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
	{4     ,opcd(ps_div)           ,0x000007fe    ,0x00000024    ,"ps_div"             },			//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	{4     ,opcd(ps_sub)           ,0x000007fe    ,0x00000028    ,"ps_sub"             },			//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	{4     ,opcd(ps_add)           ,0x000007fe    ,0x0000002a    ,"ps_add"             },			//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	{4     ,opcd(ps_sel)           ,0x0000003e    ,0x0000002e    ,"ps_sel"             },			//ps_sel 0 0 0 1 0 0 D A B C 1 0 1 1 1 Rc
	{4     ,opcd(ps_res)           ,0x001f07fe    ,0x00000030    ,"ps_res"             },			//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
	{4     ,opcd(ps_mul)           ,0x0000f83e    ,0x00000032    ,"ps_mul"             },			//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
	{4     ,opcd(ps_rsqrte)        ,0x001f07fe    ,0x00000034    ,"ps_rsqrte"          },			//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
	{4     ,opcd(ps_msub)          ,0x0000003e    ,0x00000038    ,"ps_msub"            },			//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
	{4     ,opcd(ps_madd)          ,0x0000003e    ,0x0000003a    ,"ps_madd"            },			//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
	{4     ,opcd(ps_nmsub)         ,0x0000003e    ,0x0000003c    ,"ps_nmsub"           },			//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
	{4     ,opcd(ps_nmadd)         ,0x0000003e    ,0x0000003e    ,"ps_nmadd"           },			//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
	{4     ,opcd(ps_cmpo0)         ,0x006007ff    ,0x00000040    ,"ps_cmpo0"           },			//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	{4     ,opcd(psq_lux)          ,0x0000007f    ,0x0000004c    ,"psq_lux"            },			//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
	{4     ,opcd(psq_stux)         ,0x0000007f    ,0x0000004e    ,"psq_stux"           },			//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
	{4     ,opcd(ps_neg)           ,0x001f07fe    ,0x00000050    ,"ps_neg"             },			//ps_neg 0 0 0 1 0 0 D 00000 B 0 0 0 0 1 0 1 0 0 0 Rc
	{4     ,opcd(ps_cmpu1)         ,0x006007ff    ,0x00000080    ,"ps_cmpu1"           },			//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
	{4     ,opcd(ps_mr)            ,0x001f07fe    ,0x00000090    ,"ps_mr"              },			//ps_mr 0 0 0 1 0 0 D 00000 B 0 0 0 1 0 0 1 0 0 0 Rc
	{4     ,opcd(ps_cmpo1)         ,0x006007ff    ,0x000000c0    ,"ps_cmpo1"           },			//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
	{4     ,opcd(ps_nabs)          ,0x001f07fe    ,0x00000110    ,"ps_nabs"            },			//ps_nabs 0 0 0 1 0 0 D 00000 B 0 0 1 0 0 0 1 0 0 0 Rc
	{4     ,opcd(ps_abs)           ,0x001f07fe    ,0x00000210    ,"ps_abs"             },			//ps_abs 0 0 0 1 0 0 D 00000 B 0 1 0 0 0 0 1 0 0 0 Rc
	{4     ,opcd(ps_merge00)       ,0x000007fe    ,0x00000420    ,"ps_merge00"         },			//ps_merge00 0 0 0 1 0 0 D A B 1 0 0 0 0 1 0 0 0 0 Rc
	{4     ,opcd(ps_merge01)       ,0x000007fe    ,0x00000460    ,"ps_merge01"         },			//ps_merge01 0 0 0 1 0 0 D A B 1 0 0 0 1 1 0 0 0 0 Rc
	{4     ,opcd(ps_merge10)       ,0x000007fe    ,0x000004aa    ,"ps_merge10"         },			//ps_merge10 0 0 0 1 0 0 D A B 1 0 0 1 0 1 0 1 0 1 Rc
	{4     ,opcd(ps_merge11)       ,0x000007fe    ,0x000004e0    ,"ps_merge11"         },			//ps_merge11 0 0 0 1 0 0 D A B 1 0 0 1 1 1 0 0 0 0 Rc
	{4     ,opcd(dcbz_l)           ,0x03e007ff    ,0x000007ec    ,"dcbz_l"             },			//dcbz_l 0 0 0 1 0 0 00000 A B 1 1 1 1 1 1 0 1 1 0 0
	{7     ,opcd(mulli)            ,0x00000000    ,0x00000000    ,"mulli"              },			//mulli 0 0 0 1 1 1 D A SIMM
	{8     ,opcd(subfic)           ,0x00000000    ,0x00000000    ,"subfic"             },			//subfic 0 0 1 0 0 0 D A SIMM
	{10    ,opcd(cmpli)            ,0x00400000    ,0x00000000    ,"cmpli"              },			//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
	{11    ,opcd(cmpi)             ,0x00400000    ,0x00000000    ,"cmpi"               },			//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
	{12    ,opcd(addic)            ,0x00000000    ,0x00000000    ,"addic"              },			//addic 0 0 1 1 0 0 D A SIMM
	{13    ,opcd(addic_dot)        ,0x00000000    ,0x00000000    ,"addic."             },			//addic. 0 0 1 1 0 1 D A SIMM
	{14    ,opcd(addi)             ,0x00000000    ,0x00000000    ,"addi"               },			//addi 0 0 1 1 1 0 D A SIMM
	{15    ,opcd(addis)            ,0x00000000    ,0x00000000    ,"addis"              },			//addis 0 0 1 1 1 1 D A SIMM
	{16    ,opcd(bcx)              ,0x00000000    ,0x00000000    ,"bcx"                },			//bcx 0 1 0 0 0 0 BO BI BD AA LK
	{17    ,opcd(sc)               ,0x03ffffff    ,0x00000002    ,"sc"                 },			//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
	{18    ,opcd(bx)               ,0x00000000    ,0x00000000    ,"bx"                 },			//bx 0 1 0 0 1 0 LI AA LK
	{19    ,opcd(mcrf)             ,0x0063ffff    ,0x00000000    ,"mcrf"               },			//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
	{19    ,opcd(bclrx)            ,0x0000fffe    ,0x00000020    ,"bclrx"              },			//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
	{19    ,opcd(crnor)            ,0x000007ff    ,0x00000042    ,"crnor"              },			//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
	{19    ,opcd(rfi)              ,0x03ffffff    ,0x00000064    ,"rfi"                },			//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
	{19    ,opcd(crandc)           ,0x000007ff    ,0x00000102    ,"crandc"             },			//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
	{19    ,opcd(isync)            ,0x03ffffff    ,0x0000012c    ,"isync"              },			//isync 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 1 0 0
	{19    ,opcd(crxor)            ,0x000007ff    ,0x00000182    ,"crxor"              },			//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
	{19    ,opcd(crnand)           ,0x000007ff    ,0x000001c2    ,"crnand"             },			//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
	{19    ,opcd(crand)            ,0x000007ff    ,0x00000202    ,"crand"              },			//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
	{19    ,opcd(creqv)            ,0x000007ff    ,0x00000242    ,"creqv"              },			//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
	{19    ,opcd(crorc)            ,0x000007ff    ,0x00000342    ,"crorc"              },			//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
	{19    ,opcd(cror)             ,0x000007ff    ,0x00000382    ,"cror"               },			//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
	{19    ,opcd(bcctrx)           ,0x0000fffe    ,0x00000420    ,"bcctrx"             },			//bcctrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 1 0 0 0 0 1 0 0 0 0 LK
	{20    ,opcd(rlwimix)          ,0x00000000    ,0x00000000    ,"rlwimix"            },			//rlwimix 0 1 0 1 0 0 S A SH MB ME Rc
	{21    ,opcd(rlwinmx)          ,0x00000000    ,0x00000000    ,"rlwinmx"            },			//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
	{23    ,opcd(rlwnmx)           ,0x00000000    ,0x00000000    ,"rlwnmx"             },			//rlwnmx 0 1 0 1 1 1 S A B MB ME Rc
	{24    ,opcd(ori)              ,0x00000000    ,0x00000000    ,"ori"                },			//ori 0 1 1 0 0 0 S A UIMM
	{25    ,opcd(oris)             ,0x00000000    ,0x00000000    ,"oris"               },			//oris 0 1 1 0 0 1 S A UIMM
	{26    ,opcd(xori)             ,0x00000000    ,0x00000000    ,"xori"               },			//xori 0 1 1 0 1 0 S A UIMM
	{27    ,opcd(xoris)            ,0x00000000    ,0x00000000    ,"xoris"              },			//xoris 0 1 1 0 1 1 S A UIMM
	{28    ,opcd(andi_dot)         ,0x00000000    ,0x00000000    ,"andi."              },			//andi. 0 1 1 1 0 0 S A UIMM
	{29    ,opcd(andis_dot)        ,0x00000000    ,0x00000000    ,"andis."             },			//andis. 0 1 1 1 0 1 S A UIMM
	{31    ,opcd(cmp)              ,0x004007ff    ,0x00000000    ,"cmp"                },			//cmp 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 0 0 0 0 0 0 0
	{31    ,opcd(tw)               ,0x000007ff    ,0x00000008    ,"tw"                 },			//tw 0 1 1 1 1 1 TO A B 0 0 0 0 0 0 0 1 0 0 0
	{31    ,opcd(subfcx)           ,0x000003fe    ,0x00000010    ,"subfcx"             },			//subfcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 0 0 Rc
	{31    ,opcd(addcx)            ,0x000003fe    ,0x00000014    ,"addcx"              },			//addcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 1 0 Rc
	{31    ,opcd(mulhwux)          ,0x000007fe    ,0x00000016    ,"mulhwux"            },			//mulhwux 0 1 1 1 1 1 D A B 0 0 0 0 0 0 1 0 1 1 Rc
	{31    ,opcd(mfcr)             ,0x001fffff    ,0x00000026    ,"mfcr"               },			//mfcr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0
	{31    ,opcd(lwarx)            ,0x000007ff    ,0x00000028    ,"lwarx"              },			//lwarx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 0
	{31    ,opcd(lwzx)             ,0x000007ff    ,0x0000002e    ,"lwzx"               },			//lwzx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 1 1 0
	{31    ,opcd(slwx)             ,0x000007fe    ,0x00000030    ,"slwx"               },			//slwx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 0 0 0 Rc
	{31    ,opcd(cntlzwx)          ,0x0000fffe    ,0x00000034    ,"cntlzwx"            },			//cntlzwx 0 1 1 1 1 1 S A 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 Rc
	{31    ,opcd(andx)             ,0x000007fe    ,0x00000038    ,"andx"               },			//andx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 1 0 0 Rc
	{31    ,opcd(cmpl)             ,0x004007ff    ,0x00000040    ,"cmpl"               },			//cmpl 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 1 0 0 0 0 0 0
	{31    ,opcd(subfx)            ,0x000003fe    ,0x00000050    ,"subfx"              },			//subfx 0 1 1 1 1 1 D A B OE 0 0 0 1 0 1 0 0 0 Rc
	{31    ,opcd(dcbst)            ,0x03e007ff    ,0x0000006c    ,"dcbst"              },			//dcbst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 0 1 1 0 1 1 0 0
	{31    ,opcd(lwzux)            ,0x000007ff    ,0x0000006e    ,"lwzux"              },			//lwzux 0 1 1 1 1 1 D A B 0 0 0 0 1 1 0 1 1 1 0
	{31    ,opcd(andcx)            ,0x000007fe    ,0x00000078    ,"andcx"              },			//andcx 0 1 1 1 1 1 S A B 0 0 0 0 1 1 1 1 0 0 Rc
	{31    ,opcd(mulhwx)           ,0x000007fe    ,0x00000096    ,"mulhwx"             },			//mulhwx 0 1 1 1 1 1 D A B 0 0 0 1 0 0 1 0 1 1 Rc
	{31    ,opcd(mfmsr)            ,0x001fffff    ,0x000000a6    ,"mfmsr"              },			//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
	{31    ,opcd(dcbf)             ,0x03e007ff    ,0x000000ac    ,"dcbf"               },			//dcbf 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 1 0 1 0 1 1 0 0
	{31    ,opcd(lbzx)             ,0x000007ff    ,0x000000ae    ,"lbzx"               },			//lbzx 0 1 1 1 1 1 D A B 0 0 0 1 0 1 0 1 1 1 0
	{31    ,opcd(negx)             ,0x0000fbfe    ,0x000000d0    ,"negx"               },			//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
	{31    ,opcd(lbzux)            ,0x000007ff    ,0x000000ee    ,"lbzux"              },			//lbzux 0 1 1 1 1 1 D A B 0 0 0 1 1 1 0 1 1 1 0
	{31    ,opcd(norx)             ,0x000007fe    ,0x000000f8    ,"norx"               },			//norx 0 1 1 1 1 1 S A B 0 0 0 1 1 1 1 1 0 0 Rc
	{31    ,opcd(subfex)           ,0x000003fe    ,0x00000110    ,"subfex"             },			//subfex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 0 0 Rc
	{31    ,opcd(addex)            ,0x000003fe    ,0x00000114    ,"addex"              },			//addex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 1 0 Rc
	{31    ,opcd(mtcrf)            ,0x00100fff    ,0x00000120    ,"mtcrf"              },			//mtcrf 0 1 1 1 1 1 S 0 CRM 0 0 0 1 0 0 1 0 0 0 0 0
	{31    ,opcd(mtmsr)            ,0x001fffff    ,0x00000124    ,"mtmsr"              },			//mtmsr 0 1 1 1 1 1 S 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 1 0 0
	{31    ,opcd(stwcx_dot)        ,0x000007ff    ,0x0000012d    ,"stwcx."             },			//stwcx. 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 0 1
	{31    ,opcd(stwx)             ,0x000007ff    ,0x0000012e    ,"stwx"               },			//stwx 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 1 0
	{31    ,opcd(stwux)            ,0x000007ff    ,0x0000016e    ,"stwux"              },			//stwux 0 1 1 1 1 1 S A B 0 0 1 0 1 1 0 1 1 1 0
	{31    ,opcd(subfzex)          ,0x0000fbfe    ,0x00000190    ,"subfzex"            },			//subfzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 0 0 Rc
	{31    ,opcd(addzex)           ,0x0000fbfe    ,0x00000194    ,"addzex"             },			//addzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 1 0 Rc
	{31    ,opcd(mtsr)             ,0x0010ffff    ,0x000001a4    ,"mtsr"               },			//mtsr 0 1 1 1 1 1 S 0 SR 0 0 0 0 0 0 0 1 1 0 1 0 0 1 0 0
	{31    ,opcd(stbx)             ,0x000007ff    ,0x000001ae    ,"stbx"               },			//stbx 0 1 1 1 1 1 S A B 0 0 1 1 0 1 0 1 1 1 0
	{31    ,opcd(subfmex)          ,0x0000fbfe    ,0x000001d0    ,"subfmex"            },			//subfmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 0 0 Rc
	{31    ,opcd(addmex)           ,0x0000fbfe    ,0x000001d4    ,"addmex"             },			//addmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 1 0 Rc
	{31    ,opcd(mullwx)           ,0x000003fe    ,0x000001d6    ,"mullwx"             },			//mullwx 0 1 1 1 1 1 D A B OE 0 1 1 1 0 1 0 1 1 Rc
	{31    ,opcd(mtsrin)           ,0x001f07ff    ,0x000001e4    ,"mtsrin"             },			//mtsrin 0 1 1 1 1 1 S 0 0 0 0 0 B 0 0 1 1 1 1 0 0 1 0 0
	{31    ,opcd(dcbtst)           ,0x03e007ff    ,0x000001ec    ,"dcbtst"             },			//dcbtst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 1 1 1 1 0 1 1 0 0
	{31    ,opcd(stbux)            ,0x000007ff    ,0x000001ee    ,"stbux"              },			//stbux 0 1 1 1 1 1 S A B 0 0 1 1 1 1 0 1 1 1 0
	{31    ,opcd(addx)             ,0x000003fe    ,0x00000214    ,"addx"               },			//addx 0 1 1 1 1 1 D A B OE 1 0 0 0 0 1 0 1 0 Rc
	{31    ,opcd(dcbt)             ,0x03e007ff    ,0x0000022c    ,"dcbt"               },			//dcbt 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 0 0 0 1 0 1 1 0 0
	{31    ,opcd(lhzx)             ,0x000007ff    ,0x0000022e    ,"lhzx"               },			//lhzx 0 1 1 1 1 1 D A B 0 1 0 0 0 1 0 1 1 1 0
	{31    ,opcd(eqvx)             ,0x000007fe    ,0x00000238    ,"eqvx"               },			//eqvx 0 1 1 1 1 1 S A B 0 1 0 0 0 1 1 1 0 0 Rc
	{31    ,opcd(tlbie)            ,0x03ff07ff    ,0x00000264    ,"tlbie"              },			//tlbie 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 B 0 1 0 0 1 1 0 0 1 0 0
	{31    ,opcd(eciwx)            ,0x000007ff    ,0x0000026c    ,"eciwx"              },			//eciwx 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 0 0
	{31    ,opcd(lhzux)            ,0x000007ff    ,0x0000026e    ,"lhzux"              },			//lhzux 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 1 0
	{31    ,opcd(xorx)             ,0x000007fe    ,0x00000278    ,"xorx"               },			//xorx 0 1 1 1 1 1 S A B 0 1 0 0 1 1 1 1 0 0 Rc
	{31    ,opcd(mfspr)            ,0x000007ff    ,0x000002a6    ,"mfspr"              },			//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
	{31    ,opcd(lhax)             ,0x000007ff    ,0x000002ae    ,"lhax"               },			//lhax 0 1 1 1 1 1 D A B 0 1 0 1 0 1 0 1 1 1 0
	{31    ,opcd(mftb)             ,0x000007ff    ,0x000002e6    ,"mftb"               },			//mftb 0 1 1 1 1 1 D tbr 0 1 0 1 1 1 0 0 1 1 0
	{31    ,opcd(lhaux)            ,0x000007ff    ,0x000002ee    ,"lhaux"              },			//lhaux 0 1 1 1 1 1 D A B 0 1 0 1 1 1 0 1 1 1 0
	{31    ,opcd(sthx)             ,0x000007ff    ,0x0000032e    ,"sthx"               },			//sthx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 0 1 1 1 0
	{31    ,opcd(orcx)             ,0x000007fe    ,0x00000338    ,"orcx"               },			//orcx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 1 1 0 0 Rc
	{31    ,opcd(ecowx)            ,0x000007ff    ,0x0000036c    ,"ecowx"              },			//ecowx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 0 0
	{31    ,opcd(sthux)            ,0x000007ff    ,0x0000036e    ,"sthux"              },			//sthux 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 1 0
	{31    ,opcd(orx)              ,0x000007fe    ,0x00000378    ,"orx"                },			//orx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 1 1 0 0 Rc
	{31    ,opcd(divwux)           ,0x000003fe    ,0x00000396    ,"divwux"             },			//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
	{31    ,opcd(mtspr)            ,0x000007ff    ,0x000003a6    ,"mtspr"              },			//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
	{31    ,opcd(dcbi)             ,0x03e007ff    ,0x000003ac    ,"dcbi"               },			//dcbi 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 1 1 0 1 0 1 1 0 0
	{31    ,opcd(nandx)            ,0x000007fe    ,0x000003b8    ,"nandx"              },			//nandx 0 1 1 1 1 1 S A B 0 1 1 1 0 1 1 1 0 0 Rc
	{31    ,opcd(divwx)            ,0x000003fe    ,0x000003d6    ,"divwx"              },			//divwx 0 1 1 1 1 1 D A B OE 1 1 1 1 0 1 0 1 1 Rc
	{31    ,opcd(mcrxr)            ,0x007fffff    ,0x00000400    ,"mcrxr"              },			//mcrxr 0 1 1 1 1 1 crfD 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0
	{31    ,opcd(lswx)             ,0x000007ff    ,0x0000042a    ,"lswx"               },			//lswx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 0 1 0
	{31    ,opcd(lwbrx)            ,0x000007ff    ,0x0000042c    ,"lwbrx"              },			//lwbrx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 0 0
	{31    ,opcd(lfsx)             ,0x000007ff    ,0x0000042e    ,"lfsx"               },			//lfsx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 1 0
	{31    ,opcd(srwx)             ,0x000007fe    ,0x00000430    ,"srwx"               },			//srwx 0 1 1 1 1 1 S A B 1 0 0 0 0 1 1 0 0 0 Rc
	{31    ,opcd(tlbsync)          ,0x03ffffff    ,0x0000046c    ,"tlbsync"            },			//tlbsync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 1 1 0 0
	{31    ,opcd(lfsux)            ,0x000007ff    ,0x0000046e    ,"lfsux"              },			//lfsux 0 1 1 1 1 1 D A B 1 0 0 0 1 1 0 1 1 1 0
	{31    ,opcd(mfsr)             ,0x0010ffff    ,0x000004a6    ,"mfsr"               },			//mfsr 0 1 1 1 1 1 D 0 SR 0 0 0 0 0 1 0 0 1 0 1 0 0 1 1 0
	{31    ,opcd(lswi)             ,0x000007ff    ,0x000004aa    ,"lswi"               },			//lswi 0 1 1 1 1 1 D A NB 1 0 0 1 0 1 0 1 0 1 0
	{31    ,opcd(sync)             ,0x03ffffff    ,0x000004ac    ,"sync"               },			//sync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 0 1 1 0 0
	{31    ,opcd(lfdx)             ,0x000007ff    ,0x000004ae    ,"lfdx"               },			//lfdx 0 1 1 1 1 1 D A B 1 0 0 1 0 1 0 1 1 1 0
	{31    ,opcd(lfdux)            ,0x000007ff    ,0x000004ee    ,"lfdux"              },			//lfdux 0 1 1 1 1 1 D A B 1 0 0 1 1 1 0 1 1 1 0
	{31    ,opcd(mfsrin)           ,0x001f07ff    ,0x00000526    ,"mfsrin"             },			//mfsrin 0 1 1 1 1 1 D 0 0 0 0 0 B 1 0 1 0 0 1 0 0 1 1 0
	{31    ,opcd(stswx)            ,0x000007ff    ,0x0000052a    ,"stswx"              },			//stswx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 0 1 0
	{31    ,opcd(stwbrx)           ,0x000007ff    ,0x0000052c    ,"stwbrx"             },			//stwbrx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 0 0
	{31    ,opcd(stfsx)            ,0x000007ff    ,0x0000052e    ,"stfsx"              },			//stfsx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 1 0
	{31    ,opcd(stfsux)           ,0x000007ff    ,0x0000056e    ,"stfsux"             },			//stfsux 0 1 1 1 1 1 S A B 1 0 1 0 1 1 0 1 1 1 0
	{31    ,opcd(stswi)            ,0x000007ff    ,0x000005aa    ,"stswi"              },			//stswi 0 1 1 1 1 1 S A NB 1 0 1 1 0 1 0 1 0 1 0
	{31    ,opcd(stfdx)            ,0x000007ff    ,0x000005ae    ,"stfdx"              },			//stfdx 0 1 1 1 1 1 S A B 1 0 1 1 0 1 0 1 1 1 0
	{31    ,opcd(stfdux)           ,0x000007ff    ,0x000005ee    ,"stfdux"             },			//stfdux 0 1 1 1 1 1 S A B 1 0 1 1 1 1 0 1 1 1 0
	{31    ,opcd(lhbrx)            ,0x000007ff    ,0x0000062c    ,"lhbrx"              },			//lhbrx 0 1 1 1 1 1 D A B 1 1 0 0 0 1 0 1 1 0 0
	{31    ,opcd(srawx)            ,0x000007fe    ,0x00000630    ,"srawx"              },			//srawx 0 1 1 1 1 1 S A B 1 1 0 0 0 1 1 0 0 0 Rc
	{31    ,opcd(srawix)           ,0x000007fe    ,0x00000670    ,"srawix"             },			//srawix 0 1 1 1 1 1 S A SH 1 1 0 0 1 1 1 0 0 0 Rc
	{31    ,opcd(eieio)            ,0x03ffffff    ,0x000006ac    ,"eieio"              },			//eieio 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 1 0 1 1 0 0
	{31    ,opcd(sthbrx)           ,0x000007ff    ,0x0000072c    ,"sthbrx"             },			//sthbrx 0 1 1 1 1 1 S A B 1 1 1 0 0 1 0 1 1 0 0
	{31    ,opcd(extshx)           ,0x0000fffe    ,0x00000734    ,"extshx"             },			//extshx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 0 1 1 0 1 0 Rc
	{31    ,opcd(extsbx)           ,0x0000fffe    ,0x00000774    ,"extsbx"             },			//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
	{31    ,opcd(icbi)             ,0x03e007ff    ,0x000007ac    ,"icbi"               },			//icbi 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 0 1 0 1 1 0 0
	{31    ,opcd(stfiwx)           ,0x000007ff    ,0x000007ae    ,"stfiwx"             },			//stfiwx 0 1 1 1 1 1 S A B 1 1 1 1 0 1 0 1 1 1 0
	{31    ,opcd(dcbz)             ,0x03e007ff    ,0x000007ec    ,"dcbz"               },			//dcbz 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 1 1 0 1 1 0 0
	{32    ,opcd(lwz)              ,0x00000000    ,0x00000000    ,"lwz"                },			//lwz 1 0 0 0 0 0 D A d
	{33    ,opcd(lwzu)             ,0x00000000    ,0x00000000    ,"lwzu"               },			//lwzu 1 0 0 0 0 1 D A d
	{34    ,opcd(lbz)              ,0x00000000    ,0x00000000    ,"lbz"                },			//lbz 1 0 0 0 1 0 D A d
	{35    ,opcd(lbzu)             ,0x00000000    ,0x00000000    ,"lbzu"               },			//lbzu 1 0 0 0 1 1 D A d
	{36    ,opcd(stw)              ,0x00000000    ,0x00000000    ,"stw"                },			//stw 1 0 0 1 0 0 S A d
	{37    ,opcd(stwu)             ,0x00000000    ,0x00000000    ,"stwu"               },			//stwu 1 0 0 1 0 1 S A d
	{38    ,opcd(stb)              ,0x00000000    ,0x00000000    ,"stb"                },			//stb 1 0 0 1 1 0 S A d
	{39    ,opcd(stbu)             ,0x00000000    ,0x00000000    ,"stbu"               },			//stbu 1 0 0 1 1 1 S A d
	{40    ,opcd(lhz)              ,0x00000000    ,0x00000000    ,"lhz"                },			//lhz 1 0 1 0 0 0 D A d
	{41    ,opcd(lhzu)             ,0x00000000    ,0x00000000    ,"lhzu"               },			//lhzu 1 0 1 0 0 1 D A d
	{42    ,opcd(lha)              ,0x00000000    ,0x00000000    ,"lha"                },			//lha 1 0 1 0 1 0 D A d
	{43    ,opcd(lhau)             ,0x00000000    ,0x00000000    ,"lhau"               },			//lhau 1 0 1 0 1 1 D A d
	{44    ,opcd(sth)              ,0x00000000    ,0x00000000    ,"sth"                },			//sth 1 0 1 1 0 0 S A d
	{45    ,opcd(sthu)             ,0x00000000    ,0x00000000    ,"sthu"               },			//sthu 1 0 1 1 0 1 S A d
	{46    ,opcd(lmw)              ,0x00000000    ,0x00000000    ,"lmw"                },			//lmw 1 0 1 1 1 0 D A d
	{47    ,opcd(stmw)             ,0x00000000    ,0x00000000    ,"stmw"               },			//stmw 1 0 1 1 1 1 S A d
	{48    ,opcd(lfs)              ,0x00000000    ,0x00000000    ,"lfs"                },			//lfs 1 1 0 0 0 0 D A d
	{49    ,opcd(lfsu)             ,0x00000000    ,0x00000000    ,"lfsu"               },			//lfsu 1 1 0 0 0 1 D A d
	{50    ,opcd(lfd)              ,0x00000000    ,0x00000000    ,"lfd"                },			//lfd 1 1 0 0 1 0 D A d
	{51    ,opcd(lfdu)             ,0x00000000    ,0x00000000    ,"lfdu"               },			//lfdu 1 1 0 0 1 1 D A d
	{52    ,opcd(stfs)             ,0x00000000    ,0x00000000    ,"stfs"               },			//stfs 1 1 0 1 0 0 S A d
	{53    ,opcd(stfsu)            ,0x00000000    ,0x00000000    ,"stfsu"              },			//stfsu 1 1 0 1 0 1 S A d
	{54    ,opcd(stfd)             ,0x00000000    ,0x00000000    ,"stfd"               },			//stfd 1 1 0 1 1 0 S A d
	{55    ,opcd(stfdu)            ,0x00000000    ,0x00000000    ,"stfdu"              },			//stfdu 1 1 0 1 1 1 S A d
	{56    ,opcd(psq_l)            ,0x00000000    ,0x00000000    ,"psq_l"              },			//psq_l 1 1 1 0 0 0 D A w i d12
	{57    ,opcd(psq_lu)           ,0x00000000    ,0x00000000    ,"psq_lu"             },			//psq_lu 1 1 1 0 0 1 D A w i d12
	{59    ,opcd(fdivsx)           ,0x000007fe    ,0x00000024    ,"fdivsx"             },			//fdivsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	{59    ,opcd(fsubsx)           ,0x000007fe    ,0x00000028    ,"fsubsx"             },			//fsubsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	{59    ,opcd(faddsx)           ,0x000007fe    ,0x0000002a    ,"faddsx"             },			//faddsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	{59    ,opcd(fresx)            ,0x001f07fe    ,0x00000030    ,"fresx"              },			//fresx 1 1 1 0 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 0 0 Rc
	{59    ,opcd(fmulsx)           ,0x0000f83e    ,0x00000032    ,"fmulsx"             },			//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	{59    ,opcd(fmsubsx)          ,0x0000003e    ,0x00000038    ,"fmsubsx"            },			//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
	{59    ,opcd(fmaddsx)          ,0x0000003e    ,0x0000003a    ,"fmaddsx"            },			//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
	{59    ,opcd(fnmsubsx)         ,0x0000003e    ,0x0000003c    ,"fnmsubsx"           },			//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
	{59    ,opcd(fnmaddsx)         ,0x0000003e    ,0x0000003e    ,"fnmaddsx"           },			//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
	{60    ,opcd(psq_st)           ,0x00000000    ,0x00000000    ,"psq_st"             },			//psq_st 1 1 1 1 0 0 S A w i d12
	{61    ,opcd(psq_stu)          ,0x00000000    ,0x00000000    ,"psq_stu"            },			//psq_stu 1 1 1 1 0 1 S A w i d12
	{63    ,opcd(fcmpu)            ,0x006007ff    ,0x00000000    ,"fcmpu"              },			//fcmpu 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	{63    ,opcd(frspx)            ,0x001f07fe    ,0x00000018    ,"frspx"              },			//frspx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 0 0 Rc
	{63    ,opcd(fctiwx)           ,0x001f07fe    ,0x0000001c    ,"fctiwx"             },			//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
	{63    ,opcd(fctiwzx)          ,0x001f07fe    ,0x0000001e    ,"fctiwzx"            },			//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
	{63    ,opcd(fdivx)            ,0x000007fe    ,0x00000024    ,"fdivx"              },			//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	{63    ,opcd(fsubx)            ,0x000007fe    ,0x00000028    ,"fsubx"              },			//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	{63    ,opcd(faddx)            ,0x000007fe    ,0x0000002a    ,"faddx"              },			//faddx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	{63    ,opcd(fselx)            ,0x0000003e    ,0x0000002e    ,"fselx"              },			//fselx 1 1 1 1 1 1 D A B C 1 0 1 1 1 Rc
	{63    ,opcd(fmulx)            ,0x0000f83e    ,0x00000032    ,"fmulx"              },			//fmulx 1 1 1 1 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	{63    ,opcd(frsqrtex)         ,0x001f07fe    ,0x00000034    ,"frsqrtex"           },			//frsqrtex 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 1 0 Rc
	{63    ,opcd(fmsubx)           ,0x0000003e    ,0x00000038    ,"fmsubx"             },			//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
	{63    ,opcd(fmaddx)           ,0x0000003e    ,0x0000003a    ,"fmaddx"             },			//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
	{63    ,opcd(fnmsubx)          ,0x0000003e    ,0x0000003c    ,"fnmsubx"            },			//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
	{63    ,opcd(fnmaddx)          ,0x0000003e    ,0x0000003e    ,"fnmaddx"            },			//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
	{63    ,opcd(fcmpo)            ,0x006007ff    ,0x00000040    ,"fcmpo"              },			//fcmpo 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	{63    ,opcd(mtfsb1x)          ,0x001ffffe    ,0x0000004c    ,"mtfsb1x"            },			//mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
	{63    ,opcd(fnegx)            ,0x001f07fe    ,0x00000050    ,"fnegx"              },			//fnegx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 1 0 1 0 0 0 Rc
	{63    ,opcd(mcrfs)            ,0x0063ffff    ,0x00000080    ,"mcrfs"              },			//mcrfs 1 1 1 1 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0
	{63    ,opcd(mtfsb0x)          ,0x001ffffe    ,0x0000008c    ,"mtfsb0x"            },			//mtfsb0x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 Rc
	{63    ,opcd(fmrx)             ,0x001f07fe    ,0x00000090    ,"fmrx"               },			//fmrx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 1 0 0 1 0 0 0 Rc
	{63    ,opcd(mtfsfix)          ,0x007f0ffe    ,0x0000010c    ,"mtfsfix"            },			//mtfsfix 1 1 1 1 1 1 crfD 0 0 0 0 0 0 0 IMM 0 0 0 1 0 0 0 0 1 1 0 Rc
	{63    ,opcd(fnabsx)           ,0x001f07fe    ,0x00000110    ,"fnabsx"             },			//fnabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 1 0 0 0 1 0 0 0 Rc
	{63    ,opcd(fabsx)            ,0x001f07fe    ,0x00000210    ,"fabsx"              },			//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
	{63    ,opcd(mffsx)            ,0x001ffffe    ,0x0000048e    ,"mffsx"              },			//mffsx 1 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 0 1 1 1 Rc
	{63    ,opcd(mtfsfx)           ,0x020107fe    ,0x0000058e    ,"mtfsfx"             },			//mtfsfx 1 1 1 1 1 1 0 FM 0 B 1 0 1 1 0 0 0 1 1 1 Rc
//Generated by nullGC Opcode Helper/Verifyer v 1.0.0

	{0     ,0                      ,0               ,0             ,0}
};
#undef op

opcode_handlerFP* build_table_function_suba(vector<cpu_opcode_entry*>* list,u32 hb)
{
	u32 matched_bits		= 0;
	u32 not_matched_bits	= 0x3FFFFFF - matched_bits;
	if (list->size()==1)
	{
		cpu_opcode_entry* oe=list[0][0];
		if ((not_matched_bits&oe->opcode_mask)==oe->opcode_key)
		{
			return oe->handler;
		}
		else
			return opcd(i_nimp);
	}
	else
		return opcd(i_nimp);
}

opcode_handlerFP* build_table_function(vector<cpu_opcode_entry*>* list,u32 hb)
{
	u32 matched_bits		= 0;
	u32 not_matched_bits	= 0x3FFFFFF - matched_bits;
	if (list->size()==1)
	{
		cpu_opcode_entry* oe=list[0][0];
		if ((not_matched_bits&oe->opcode_mask)==oe->opcode_key)
		{
			return oe->handler;
		}
		else
			return opcd(i_nimp);
	}
	else
		return opcd(i_nimp);
}

bool built_opcode_decoders=false;
void build_opcode_decode()
{
	if (built_opcode_decoders)
		return;
	built_opcode_decoders=true;
	vector<cpu_opcode_entry*> lists[64];

	for (u32 i=0;cpu_opcode_list[i].handler;i++)
	{
		u32 function=cpu_opcode_list[i].function;
		lists[function].push_back(&cpu_opcode_list[i]);
	}

	for (u32 i=0;i<64;i++)	
	{
		if (lists[i].size()==0)
			opPtr[i]=opcd(i_nimp);
		else
			opPtr[i]=build_table_function(&lists[i],i);
	}
}