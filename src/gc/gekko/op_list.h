#pragma once
#include "cpu_ops.h"

#define opcd_id(str) str##_id
enum OpcodeIDs
{
   //bo    ,handler                ,mask          ,key           ,dissasm                			// original opcode
	opcd_id(twi),	//twi 0 0 0 0 1 1 TO A SIMM
	opcd_id(ps_cmpu0),	//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	opcd_id(psq_lx),	//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
	opcd_id(psq_stx),	//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
	opcd_id(ps_sum0),	//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
	opcd_id(ps_sum1),	//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
	opcd_id(ps_muls0),	//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
	opcd_id(ps_muls1),	//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
	opcd_id(ps_madds0),	//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
	opcd_id(ps_madds1),	//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
	opcd_id(ps_div),	//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd_id(ps_sub),	//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd_id(ps_add),	//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd_id(ps_sel),	//ps_sel 0 0 0 1 0 0 D A B C 1 0 1 1 1 Rc
	opcd_id(ps_res),	//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
	opcd_id(ps_mul),	//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
	opcd_id(ps_rsqrte),	//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
	opcd_id(ps_msub),	//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
	opcd_id(ps_madd),	//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
	opcd_id(ps_nmsub),	//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
	opcd_id(ps_nmadd),	//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
	opcd_id(ps_cmpo0),	//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	opcd_id(psq_lux),	//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
	opcd_id(psq_stux),	//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
	opcd_id(ps_neg),	//ps_neg 0 0 0 1 0 0 D 00000 B 0 0 0 0 1 0 1 0 0 0 Rc
	opcd_id(ps_cmpu1),	//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
	opcd_id(ps_mr),	//ps_mr 0 0 0 1 0 0 D 00000 B 0 0 0 1 0 0 1 0 0 0 Rc
	opcd_id(ps_cmpo1),	//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
	opcd_id(ps_nabs),	//ps_nabs 0 0 0 1 0 0 D 00000 B 0 0 1 0 0 0 1 0 0 0 Rc
	opcd_id(ps_abs),	//ps_abs 0 0 0 1 0 0 D 00000 B 0 1 0 0 0 0 1 0 0 0 Rc
	opcd_id(ps_merge00),	//ps_merge00 0 0 0 1 0 0 D A B 1 0 0 0 0 1 0 0 0 0 Rc
	opcd_id(ps_merge01),	//ps_merge01 0 0 0 1 0 0 D A B 1 0 0 0 1 1 0 0 0 0 Rc
	opcd_id(ps_merge10),	//ps_merge10 0 0 0 1 0 0 D A B 1 0 0 1 0 1 0 1 0 1 Rc
	opcd_id(ps_merge11),	//ps_merge11 0 0 0 1 0 0 D A B 1 0 0 1 1 1 0 0 0 0 Rc
	opcd_id(dcbz_l),	//dcbz_l 0 0 0 1 0 0 00000 A B 1 1 1 1 1 1 0 1 1 0 0
	opcd_id(mulli),	//mulli 0 0 0 1 1 1 D A SIMM
	opcd_id(subfic),	//subfic 0 0 1 0 0 0 D A SIMM
	opcd_id(cmpli),	//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
	opcd_id(cmpi),	//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
	opcd_id(addic),	//addic 0 0 1 1 0 0 D A SIMM
	opcd_id(addic_dot),	//addic. 0 0 1 1 0 1 D A SIMM
	opcd_id(addi),	//addi 0 0 1 1 1 0 D A SIMM
	opcd_id(addis),	//addis 0 0 1 1 1 1 D A SIMM
	opcd_id(bcx),	//bcx 0 1 0 0 0 0 BO BI BD AA LK
	opcd_id(sc),	//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
	opcd_id(bx),	//bx 0 1 0 0 1 0 LI AA LK
	opcd_id(mcrf),	//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
	opcd_id(bclrx),	//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
	opcd_id(crnor),	//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
	opcd_id(rfi),	//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
	opcd_id(crandc),	//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
	opcd_id(isync),	//isync 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 1 0 0
	opcd_id(crxor),	//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
	opcd_id(crnand),	//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
	opcd_id(crand),	//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
	opcd_id(creqv),	//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
	opcd_id(crorc),	//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
	opcd_id(cror),	//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
	opcd_id(bcctrx),	//bcctrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 1 0 0 0 0 1 0 0 0 0 LK
	opcd_id(rlwimix),	//rlwimix 0 1 0 1 0 0 S A SH MB ME Rc
	opcd_id(rlwinmx),	//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
	opcd_id(rlwnmx),	//rlwnmx 0 1 0 1 1 1 S A B MB ME Rc
	opcd_id(ori),	//ori 0 1 1 0 0 0 S A UIMM
	opcd_id(oris),	//oris 0 1 1 0 0 1 S A UIMM
	opcd_id(xori),	//xori 0 1 1 0 1 0 S A UIMM
	opcd_id(xoris),	//xoris 0 1 1 0 1 1 S A UIMM
	opcd_id(andi_dot),	//andi. 0 1 1 1 0 0 S A UIMM
	opcd_id(andis_dot),	//andis. 0 1 1 1 0 1 S A UIMM
	opcd_id(cmp),	//cmp 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 0 0 0 0 0 0 0
	opcd_id(tw),	//tw 0 1 1 1 1 1 TO A B 0 0 0 0 0 0 0 1 0 0 0
	opcd_id(subfcx),	//subfcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 0 0 Rc
	opcd_id(addcx),	//addcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 1 0 Rc
	opcd_id(mulhwux),	//mulhwux 0 1 1 1 1 1 D A B 0 0 0 0 0 0 1 0 1 1 Rc
	opcd_id(mfcr),	//mfcr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0
	opcd_id(lwarx),	//lwarx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 0
	opcd_id(lwzx),	//lwzx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 1 1 0
	opcd_id(slwx),	//slwx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 0 0 0 Rc
	opcd_id(cntlzwx),	//cntlzwx 0 1 1 1 1 1 S A 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 Rc
	opcd_id(andx),	//andx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 1 0 0 Rc
	opcd_id(cmpl),	//cmpl 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 1 0 0 0 0 0 0
	opcd_id(subfx),	//subfx 0 1 1 1 1 1 D A B OE 0 0 0 1 0 1 0 0 0 Rc
	opcd_id(dcbst),	//dcbst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 0 1 1 0 1 1 0 0
	opcd_id(lwzux),	//lwzux 0 1 1 1 1 1 D A B 0 0 0 0 1 1 0 1 1 1 0
	opcd_id(andcx),	//andcx 0 1 1 1 1 1 S A B 0 0 0 0 1 1 1 1 0 0 Rc
	opcd_id(mulhwx),	//mulhwx 0 1 1 1 1 1 D A B 0 0 0 1 0 0 1 0 1 1 Rc
	opcd_id(mfmsr),	//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
	opcd_id(dcbf),	//dcbf 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 1 0 1 0 1 1 0 0
	opcd_id(lbzx),	//lbzx 0 1 1 1 1 1 D A B 0 0 0 1 0 1 0 1 1 1 0
	opcd_id(negx),	//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
	opcd_id(lbzux),	//lbzux 0 1 1 1 1 1 D A B 0 0 0 1 1 1 0 1 1 1 0
	opcd_id(norx),	//norx 0 1 1 1 1 1 S A B 0 0 0 1 1 1 1 1 0 0 Rc
	opcd_id(subfex),	//subfex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 0 0 Rc
	opcd_id(addex),	//addex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 1 0 Rc
	opcd_id(mtcrf),	//mtcrf 0 1 1 1 1 1 S 0 CRM 0 0 0 1 0 0 1 0 0 0 0 0
	opcd_id(mtmsr),	//mtmsr 0 1 1 1 1 1 S 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 1 0 0
	opcd_id(stwcx_dot),	//stwcx. 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 0 1
	opcd_id(stwx),	//stwx 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 1 0
	opcd_id(stwux),	//stwux 0 1 1 1 1 1 S A B 0 0 1 0 1 1 0 1 1 1 0
	opcd_id(subfzex),	//subfzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 0 0 Rc
	opcd_id(addzex),	//addzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 1 0 Rc
	opcd_id(mtsr),	//mtsr 0 1 1 1 1 1 S 0 SR 0 0 0 0 0 0 0 1 1 0 1 0 0 1 0 0
	opcd_id(stbx),	//stbx 0 1 1 1 1 1 S A B 0 0 1 1 0 1 0 1 1 1 0
	opcd_id(subfmex),	//subfmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 0 0 Rc
	opcd_id(addmex),	//addmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 1 0 Rc
	opcd_id(mullwx),	//mullwx 0 1 1 1 1 1 D A B OE 0 1 1 1 0 1 0 1 1 Rc
	opcd_id(mtsrin),	//mtsrin 0 1 1 1 1 1 S 0 0 0 0 0 B 0 0 1 1 1 1 0 0 1 0 0
	opcd_id(dcbtst),	//dcbtst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 1 1 1 1 0 1 1 0 0
	opcd_id(stbux),	//stbux 0 1 1 1 1 1 S A B 0 0 1 1 1 1 0 1 1 1 0
	opcd_id(addx),	//addx 0 1 1 1 1 1 D A B OE 1 0 0 0 0 1 0 1 0 Rc
	opcd_id(dcbt),	//dcbt 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 0 0 0 1 0 1 1 0 0
	opcd_id(lhzx),	//lhzx 0 1 1 1 1 1 D A B 0 1 0 0 0 1 0 1 1 1 0
	opcd_id(eqvx),	//eqvx 0 1 1 1 1 1 S A B 0 1 0 0 0 1 1 1 0 0 Rc
	opcd_id(tlbie),	//tlbie 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 B 0 1 0 0 1 1 0 0 1 0 0
	opcd_id(eciwx),	//eciwx 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 0 0
	opcd_id(lhzux),	//lhzux 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 1 0
	opcd_id(xorx),	//xorx 0 1 1 1 1 1 S A B 0 1 0 0 1 1 1 1 0 0 Rc
	opcd_id(mfspr),	//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
	opcd_id(lhax),	//lhax 0 1 1 1 1 1 D A B 0 1 0 1 0 1 0 1 1 1 0
	opcd_id(mftb),	//mftb 0 1 1 1 1 1 D tbr 0 1 0 1 1 1 0 0 1 1 0
	opcd_id(lhaux),	//lhaux 0 1 1 1 1 1 D A B 0 1 0 1 1 1 0 1 1 1 0
	opcd_id(sthx),	//sthx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 0 1 1 1 0
	opcd_id(orcx),	//orcx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 1 1 0 0 Rc
	opcd_id(ecowx),	//ecowx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 0 0
	opcd_id(sthux),	//sthux 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 1 0
	opcd_id(orx),	//orx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 1 1 0 0 Rc
	opcd_id(divwux),	//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
	opcd_id(mtspr),	//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
	opcd_id(dcbi),	//dcbi 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 1 1 0 1 0 1 1 0 0
	opcd_id(nandx),	//nandx 0 1 1 1 1 1 S A B 0 1 1 1 0 1 1 1 0 0 Rc
	opcd_id(divwx),	//divwx 0 1 1 1 1 1 D A B OE 1 1 1 1 0 1 0 1 1 Rc
	opcd_id(mcrxr),	//mcrxr 0 1 1 1 1 1 crfD 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0
	opcd_id(lswx),	//lswx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 0 1 0
	opcd_id(lwbrx),	//lwbrx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 0 0
	opcd_id(lfsx),	//lfsx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 1 0
	opcd_id(srwx),	//srwx 0 1 1 1 1 1 S A B 1 0 0 0 0 1 1 0 0 0 Rc
	opcd_id(tlbsync),	//tlbsync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 1 1 0 0
	opcd_id(lfsux),	//lfsux 0 1 1 1 1 1 D A B 1 0 0 0 1 1 0 1 1 1 0
	opcd_id(mfsr),	//mfsr 0 1 1 1 1 1 D 0 SR 0 0 0 0 0 1 0 0 1 0 1 0 0 1 1 0
	opcd_id(lswi),	//lswi 0 1 1 1 1 1 D A NB 1 0 0 1 0 1 0 1 0 1 0
	opcd_id(sync),	//sync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 0 1 1 0 0
	opcd_id(lfdx),	//lfdx 0 1 1 1 1 1 D A B 1 0 0 1 0 1 0 1 1 1 0
	opcd_id(lfdux),	//lfdux 0 1 1 1 1 1 D A B 1 0 0 1 1 1 0 1 1 1 0
	opcd_id(mfsrin),	//mfsrin 0 1 1 1 1 1 D 0 0 0 0 0 B 1 0 1 0 0 1 0 0 1 1 0
	opcd_id(stswx),	//stswx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 0 1 0
	opcd_id(stwbrx),	//stwbrx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 0 0
	opcd_id(stfsx),	//stfsx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 1 0
	opcd_id(stfsux),	//stfsux 0 1 1 1 1 1 S A B 1 0 1 0 1 1 0 1 1 1 0
	opcd_id(stswi),	//stswi 0 1 1 1 1 1 S A NB 1 0 1 1 0 1 0 1 0 1 0
	opcd_id(stfdx),	//stfdx 0 1 1 1 1 1 S A B 1 0 1 1 0 1 0 1 1 1 0
	opcd_id(stfdux),	//stfdux 0 1 1 1 1 1 S A B 1 0 1 1 1 1 0 1 1 1 0
	opcd_id(lhbrx),	//lhbrx 0 1 1 1 1 1 D A B 1 1 0 0 0 1 0 1 1 0 0
	opcd_id(srawx),	//srawx 0 1 1 1 1 1 S A B 1 1 0 0 0 1 1 0 0 0 Rc
	opcd_id(srawix),	//srawix 0 1 1 1 1 1 S A SH 1 1 0 0 1 1 1 0 0 0 Rc
	opcd_id(eieio),	//eieio 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 1 0 1 1 0 0
	opcd_id(sthbrx),	//sthbrx 0 1 1 1 1 1 S A B 1 1 1 0 0 1 0 1 1 0 0
	opcd_id(extshx),	//extshx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 0 1 1 0 1 0 Rc
	opcd_id(extsbx),	//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
	opcd_id(icbi),	//icbi 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 0 1 0 1 1 0 0
	opcd_id(stfiwx),	//stfiwx 0 1 1 1 1 1 S A B 1 1 1 1 0 1 0 1 1 1 0
	opcd_id(dcbz),	//dcbz 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 1 1 0 1 1 0 0
	opcd_id(lwz),	//lwz 1 0 0 0 0 0 D A d
	opcd_id(lwzu),	//lwzu 1 0 0 0 0 1 D A d
	opcd_id(lbz),	//lbz 1 0 0 0 1 0 D A d
	opcd_id(lbzu),	//lbzu 1 0 0 0 1 1 D A d
	opcd_id(stw),	//stw 1 0 0 1 0 0 S A d
	opcd_id(stwu),	//stwu 1 0 0 1 0 1 S A d
	opcd_id(stb),	//stb 1 0 0 1 1 0 S A d
	opcd_id(stbu),	//stbu 1 0 0 1 1 1 S A d
	opcd_id(lhz),	//lhz 1 0 1 0 0 0 D A d
	opcd_id(lhzu),	//lhzu 1 0 1 0 0 1 D A d
	opcd_id(lha),	//lha 1 0 1 0 1 0 D A d
	opcd_id(lhau),	//lhau 1 0 1 0 1 1 D A d
	opcd_id(sth),	//sth 1 0 1 1 0 0 S A d
	opcd_id(sthu),	//sthu 1 0 1 1 0 1 S A d
	opcd_id(lmw),	//lmw 1 0 1 1 1 0 D A d
	opcd_id(stmw),	//stmw 1 0 1 1 1 1 S A d
	opcd_id(lfs),	//lfs 1 1 0 0 0 0 D A d
	opcd_id(lfsu),	//lfsu 1 1 0 0 0 1 D A d
	opcd_id(lfd),	//lfd 1 1 0 0 1 0 D A d
	opcd_id(lfdu),	//lfdu 1 1 0 0 1 1 D A d
	opcd_id(stfs),	//stfs 1 1 0 1 0 0 S A d
	opcd_id(stfsu),	//stfsu 1 1 0 1 0 1 S A d
	opcd_id(stfd),	//stfd 1 1 0 1 1 0 S A d
	opcd_id(stfdu),	//stfdu 1 1 0 1 1 1 S A d
	opcd_id(psq_l),	//psq_l 1 1 1 0 0 0 D A w i d12
	opcd_id(psq_lu),	//psq_lu 1 1 1 0 0 1 D A w i d12
	opcd_id(fdivsx),	//fdivsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd_id(fsubsx),	//fsubsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd_id(faddsx),	//faddsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd_id(fresx),	//fresx 1 1 1 0 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 0 0 Rc
	opcd_id(fmulsx),	//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	opcd_id(fmsubsx),	//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
	opcd_id(fmaddsx),	//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
	opcd_id(fnmsubsx),	//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
	opcd_id(fnmaddsx),	//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
	opcd_id(psq_st),	//psq_st 1 1 1 1 0 0 S A w i d12
	opcd_id(psq_stu),	//psq_stu 1 1 1 1 0 1 S A w i d12
	opcd_id(fcmpu),	//fcmpu 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	opcd_id(frspx),	//frspx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 0 0 Rc
	opcd_id(fctiwx),	//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
	opcd_id(fctiwzx),	//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
	opcd_id(fdivx),	//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd_id(fsubx),	//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd_id(faddx),	//faddx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd_id(fselx),	//fselx 1 1 1 1 1 1 D A B C 1 0 1 1 1 Rc
	opcd_id(fmulx),	//fmulx 1 1 1 1 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	opcd_id(frsqrtex),	//frsqrtex 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 1 0 Rc
	opcd_id(fmsubx),	//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
	opcd_id(fmaddx),	//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
	opcd_id(fnmsubx),	//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
	opcd_id(fnmaddx),	//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
	opcd_id(fcmpo),	//fcmpo 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	opcd_id(mtfsb1x),	//mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
	opcd_id(fnegx),	//fnegx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 1 0 1 0 0 0 Rc
	opcd_id(mcrfs),	//mcrfs 1 1 1 1 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0
	opcd_id(mtfsb0x),	//mtfsb0x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 Rc
	opcd_id(fmrx),	//fmrx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 1 0 0 1 0 0 0 Rc
	opcd_id(mtfsfix),	//mtfsfix 1 1 1 1 1 1 crfD 0 0 0 0 0 0 0 IMM 0 0 0 1 0 0 0 0 1 1 0 Rc
	opcd_id(fnabsx),	//fnabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 1 0 0 0 1 0 0 0 Rc
	opcd_id(fabsx),	//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
	opcd_id(mffsx),	//mffsx 1 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 0 1 1 1 Rc
	opcd_id(mtfsfx),	//mtfsfx 1 1 1 1 1 1 0 FM 0 B 1 0 1 1 0 0 0 1 1 1 Rc
//Generated by nullGC Opcode Helper/Verifyer v 1.0.0
};
#undef op

extern cpu_opcode_entry cpu_opcode_list[];