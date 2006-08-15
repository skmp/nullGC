#pragma once
#include "cpu_ops.h"

#define opcd(str) str##_id
enum OpcodeIDs
{
   //bo    ,handler                ,mask          ,key           ,dissasm                			// original opcode
	opcd(twi),	//twi 0 0 0 0 1 1 TO A SIMM
	opcd(ps_cmpu0),	//ps_cmpu0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	opcd(psq_lx),	//psq_lx 0 0 0 1 0 0 D A B w i 0 0 0 1 1 0 0
	opcd(psq_stx),	//psq_stx 0 0 0 1 0 0 S A B w i 0 0 0 1 1 1 0
	opcd(ps_sum0),	//ps_sum0 0 0 0 1 0 0 D A B C 0 1 0 1 0 Rc
	opcd(ps_sum1),	//ps_sum1 0 0 0 1 0 0 D A B C 0 1 0 1 1 Rc
	opcd(ps_muls0),	//ps_muls0 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 0 Rc
	opcd(ps_muls1),	//ps_muls1 0 0 0 1 0 0 D A 0 0 0 0 0 C 0 1 1 0 1 Rc
	opcd(ps_madds0),	//ps_madds0 0 0 0 1 0 0 D A B C 0 1 1 1 0 Rc
	opcd(ps_madds1),	//ps_madds1 0 0 0 1 0 0 D A B C 0 1 1 1 1 Rc
	opcd(ps_div),	//ps_div 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd(ps_sub),	//ps_sub 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd(ps_add),	//ps_add 0 0 0 1 0 0 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd(ps_sel),	//ps_sel 0 0 0 1 0 0 D A B C 1 0 1 1 1 Rc
	opcd(ps_res),	//ps_res 0 0 0 1 0 0 D 00000 B 00000 1 1 0 0 0 Rc
	opcd(ps_mul),	//ps_mul 0 0 0 1 0 0 D A 00000 C 1 1 0 0 1 Rc
	opcd(ps_rsqrte),	//ps_rsqrte 0 0 0 1 0 0 D 00000 B 00000 1 1 0 1 0 Rc
	opcd(ps_msub),	//ps_msub 0 0 0 1 0 0 D A B C 1 1 1 0 0 Rc
	opcd(ps_madd),	//ps_madd 0 0 0 1 0 0 D A B C 1 1 1 0 1 Rc
	opcd(ps_nmsub),	//ps_nmsub 0 0 0 1 0 0 D A B C 1 1 1 1 0 Rc
	opcd(ps_nmadd),	//ps_nmadd 0 0 0 1 0 0 D A B C 1 1 1 1 1 Rc
	opcd(ps_cmpo0),	//ps_cmpo0 0 0 0 1 0 0 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	opcd(psq_lux),	//psq_lux 0 0 0 1 0 0 D A B w i 1 0 0 1 1 0 0
	opcd(psq_stux),	//psq_stux 0 0 0 1 0 0 S A B w i 1 0 0 1 1 1 0
	opcd(ps_neg),	//ps_neg 0 0 0 1 0 0 D 00000 B 0 0 0 0 1 0 1 0 0 0 Rc
	opcd(ps_cmpu1),	//ps_cmpu1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 0 0 0 0 0 0 0
	opcd(ps_mr),	//ps_mr 0 0 0 1 0 0 D 00000 B 0 0 0 1 0 0 1 0 0 0 Rc
	opcd(ps_cmpo1),	//ps_cmpo1 0 0 0 1 0 0 crfD 00 A B 0 0 0 1 1 0 0 0 0 0 0
	opcd(ps_nabs),	//ps_nabs 0 0 0 1 0 0 D 00000 B 0 0 1 0 0 0 1 0 0 0 Rc
	opcd(ps_abs),	//ps_abs 0 0 0 1 0 0 D 00000 B 0 1 0 0 0 0 1 0 0 0 Rc
	opcd(ps_merge00),	//ps_merge00 0 0 0 1 0 0 D A B 1 0 0 0 0 1 0 0 0 0 Rc
	opcd(ps_merge01),	//ps_merge01 0 0 0 1 0 0 D A B 1 0 0 0 1 1 0 0 0 0 Rc
	opcd(ps_merge10),	//ps_merge10 0 0 0 1 0 0 D A B 1 0 0 1 0 1 0 1 0 1 Rc
	opcd(ps_merge11),	//ps_merge11 0 0 0 1 0 0 D A B 1 0 0 1 1 1 0 0 0 0 Rc
	opcd(dcbz_l),	//dcbz_l 0 0 0 1 0 0 00000 A B 1 1 1 1 1 1 0 1 1 0 0
	opcd(mulli),	//mulli 0 0 0 1 1 1 D A SIMM
	opcd(subfic),	//subfic 0 0 1 0 0 0 D A SIMM
	opcd(cmpli),	//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
	opcd(cmpi),	//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
	opcd(addic),	//addic 0 0 1 1 0 0 D A SIMM
	opcd(addic_dot),	//addic. 0 0 1 1 0 1 D A SIMM
	opcd(addi),	//addi 0 0 1 1 1 0 D A SIMM
	opcd(addis),	//addis 0 0 1 1 1 1 D A SIMM
	opcd(bcx),	//bcx 0 1 0 0 0 0 BO BI BD AA LK
	opcd(sc),	//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
	opcd(bx),	//bx 0 1 0 0 1 0 LI AA LK
	opcd(mcrf),	//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
	opcd(bclrx),	//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
	opcd(crnor),	//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
	opcd(rfi),	//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
	opcd(crandc),	//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
	opcd(isync),	//isync 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 1 0 0
	opcd(crxor),	//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
	opcd(crnand),	//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
	opcd(crand),	//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
	opcd(creqv),	//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
	opcd(crorc),	//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
	opcd(cror),	//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
	opcd(bcctrx),	//bcctrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 1 0 0 0 0 1 0 0 0 0 LK
	opcd(rlwimix),	//rlwimix 0 1 0 1 0 0 S A SH MB ME Rc
	opcd(rlwinmx),	//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
	opcd(rlwnmx),	//rlwnmx 0 1 0 1 1 1 S A B MB ME Rc
	opcd(ori),	//ori 0 1 1 0 0 0 S A UIMM
	opcd(oris),	//oris 0 1 1 0 0 1 S A UIMM
	opcd(xori),	//xori 0 1 1 0 1 0 S A UIMM
	opcd(xoris),	//xoris 0 1 1 0 1 1 S A UIMM
	opcd(andi_dot),	//andi. 0 1 1 1 0 0 S A UIMM
	opcd(andis_dot),	//andis. 0 1 1 1 0 1 S A UIMM
	opcd(cmp),	//cmp 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 0 0 0 0 0 0 0
	opcd(tw),	//tw 0 1 1 1 1 1 TO A B 0 0 0 0 0 0 0 1 0 0 0
	opcd(subfcx),	//subfcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 0 0 Rc
	opcd(addcx),	//addcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 1 0 Rc
	opcd(mulhwux),	//mulhwux 0 1 1 1 1 1 D A B 0 0 0 0 0 0 1 0 1 1 Rc
	opcd(mfcr),	//mfcr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0
	opcd(lwarx),	//lwarx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 0
	opcd(lwzx),	//lwzx 0 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 1 1 0
	opcd(slwx),	//slwx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 0 0 0 Rc
	opcd(cntlzwx),	//cntlzwx 0 1 1 1 1 1 S A 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 Rc
	opcd(andx),	//andx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 1 0 0 Rc
	opcd(cmpl),	//cmpl 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 1 0 0 0 0 0 0
	opcd(subfx),	//subfx 0 1 1 1 1 1 D A B OE 0 0 0 1 0 1 0 0 0 Rc
	opcd(dcbst),	//dcbst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 0 1 1 0 1 1 0 0
	opcd(lwzux),	//lwzux 0 1 1 1 1 1 D A B 0 0 0 0 1 1 0 1 1 1 0
	opcd(andcx),	//andcx 0 1 1 1 1 1 S A B 0 0 0 0 1 1 1 1 0 0 Rc
	opcd(mulhwx),	//mulhwx 0 1 1 1 1 1 D A B 0 0 0 1 0 0 1 0 1 1 Rc
	opcd(mfmsr),	//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
	opcd(dcbf),	//dcbf 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 1 0 1 0 1 1 0 0
	opcd(lbzx),	//lbzx 0 1 1 1 1 1 D A B 0 0 0 1 0 1 0 1 1 1 0
	opcd(negx),	//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
	opcd(lbzux),	//lbzux 0 1 1 1 1 1 D A B 0 0 0 1 1 1 0 1 1 1 0
	opcd(norx),	//norx 0 1 1 1 1 1 S A B 0 0 0 1 1 1 1 1 0 0 Rc
	opcd(subfex),	//subfex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 0 0 Rc
	opcd(addex),	//addex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 1 0 Rc
	opcd(mtcrf),	//mtcrf 0 1 1 1 1 1 S 0 CRM 0 0 0 1 0 0 1 0 0 0 0 0
	opcd(mtmsr),	//mtmsr 0 1 1 1 1 1 S 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 1 0 0
	opcd(stwcx_dot),	//stwcx. 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 0 1
	opcd(stwx),	//stwx 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 1 0
	opcd(stwux),	//stwux 0 1 1 1 1 1 S A B 0 0 1 0 1 1 0 1 1 1 0
	opcd(subfzex),	//subfzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 0 0 Rc
	opcd(addzex),	//addzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 1 0 Rc
	opcd(mtsr),	//mtsr 0 1 1 1 1 1 S 0 SR 0 0 0 0 0 0 0 1 1 0 1 0 0 1 0 0
	opcd(stbx),	//stbx 0 1 1 1 1 1 S A B 0 0 1 1 0 1 0 1 1 1 0
	opcd(subfmex),	//subfmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 0 0 Rc
	opcd(addmex),	//addmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 1 0 Rc
	opcd(mullwx),	//mullwx 0 1 1 1 1 1 D A B OE 0 1 1 1 0 1 0 1 1 Rc
	opcd(mtsrin),	//mtsrin 0 1 1 1 1 1 S 0 0 0 0 0 B 0 0 1 1 1 1 0 0 1 0 0
	opcd(dcbtst),	//dcbtst 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 1 1 1 1 0 1 1 0 0
	opcd(stbux),	//stbux 0 1 1 1 1 1 S A B 0 0 1 1 1 1 0 1 1 1 0
	opcd(addx),	//addx 0 1 1 1 1 1 D A B OE 1 0 0 0 0 1 0 1 0 Rc
	opcd(dcbt),	//dcbt 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 0 0 0 1 0 1 1 0 0
	opcd(lhzx),	//lhzx 0 1 1 1 1 1 D A B 0 1 0 0 0 1 0 1 1 1 0
	opcd(eqvx),	//eqvx 0 1 1 1 1 1 S A B 0 1 0 0 0 1 1 1 0 0 Rc
	opcd(tlbie),	//tlbie 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 B 0 1 0 0 1 1 0 0 1 0 0
	opcd(eciwx),	//eciwx 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 0 0
	opcd(lhzux),	//lhzux 0 1 1 1 1 1 D A B 0 1 0 0 1 1 0 1 1 1 0
	opcd(xorx),	//xorx 0 1 1 1 1 1 S A B 0 1 0 0 1 1 1 1 0 0 Rc
	opcd(mfspr),	//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
	opcd(lhax),	//lhax 0 1 1 1 1 1 D A B 0 1 0 1 0 1 0 1 1 1 0
	opcd(mftb),	//mftb 0 1 1 1 1 1 D tbr 0 1 0 1 1 1 0 0 1 1 0
	opcd(lhaux),	//lhaux 0 1 1 1 1 1 D A B 0 1 0 1 1 1 0 1 1 1 0
	opcd(sthx),	//sthx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 0 1 1 1 0
	opcd(orcx),	//orcx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 1 1 0 0 Rc
	opcd(ecowx),	//ecowx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 0 0
	opcd(sthux),	//sthux 0 1 1 1 1 1 S A B 0 1 1 0 1 1 0 1 1 1 0
	opcd(orx),	//orx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 1 1 0 0 Rc
	opcd(divwux),	//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
	opcd(mtspr),	//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
	opcd(dcbi),	//dcbi 0 1 1 1 1 1 0 0 0 0 0 A B 0 1 1 1 0 1 0 1 1 0 0
	opcd(nandx),	//nandx 0 1 1 1 1 1 S A B 0 1 1 1 0 1 1 1 0 0 Rc
	opcd(divwx),	//divwx 0 1 1 1 1 1 D A B OE 1 1 1 1 0 1 0 1 1 Rc
	opcd(mcrxr),	//mcrxr 0 1 1 1 1 1 crfD 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0
	opcd(lswx),	//lswx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 0 1 0
	opcd(lwbrx),	//lwbrx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 0 0
	opcd(lfsx),	//lfsx 0 1 1 1 1 1 D A B 1 0 0 0 0 1 0 1 1 1 0
	opcd(srwx),	//srwx 0 1 1 1 1 1 S A B 1 0 0 0 0 1 1 0 0 0 Rc
	opcd(tlbsync),	//tlbsync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 1 1 0 0
	opcd(lfsux),	//lfsux 0 1 1 1 1 1 D A B 1 0 0 0 1 1 0 1 1 1 0
	opcd(mfsr),	//mfsr 0 1 1 1 1 1 D 0 SR 0 0 0 0 0 1 0 0 1 0 1 0 0 1 1 0
	opcd(lswi),	//lswi 0 1 1 1 1 1 D A NB 1 0 0 1 0 1 0 1 0 1 0
	opcd(sync),	//sync 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 0 1 1 0 0
	opcd(lfdx),	//lfdx 0 1 1 1 1 1 D A B 1 0 0 1 0 1 0 1 1 1 0
	opcd(lfdux),	//lfdux 0 1 1 1 1 1 D A B 1 0 0 1 1 1 0 1 1 1 0
	opcd(mfsrin),	//mfsrin 0 1 1 1 1 1 D 0 0 0 0 0 B 1 0 1 0 0 1 0 0 1 1 0
	opcd(stswx),	//stswx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 0 1 0
	opcd(stwbrx),	//stwbrx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 0 0
	opcd(stfsx),	//stfsx 0 1 1 1 1 1 S A B 1 0 1 0 0 1 0 1 1 1 0
	opcd(stfsux),	//stfsux 0 1 1 1 1 1 S A B 1 0 1 0 1 1 0 1 1 1 0
	opcd(stswi),	//stswi 0 1 1 1 1 1 S A NB 1 0 1 1 0 1 0 1 0 1 0
	opcd(stfdx),	//stfdx 0 1 1 1 1 1 S A B 1 0 1 1 0 1 0 1 1 1 0
	opcd(stfdux),	//stfdux 0 1 1 1 1 1 S A B 1 0 1 1 1 1 0 1 1 1 0
	opcd(lhbrx),	//lhbrx 0 1 1 1 1 1 D A B 1 1 0 0 0 1 0 1 1 0 0
	opcd(srawx),	//srawx 0 1 1 1 1 1 S A B 1 1 0 0 0 1 1 0 0 0 Rc
	opcd(srawix),	//srawix 0 1 1 1 1 1 S A SH 1 1 0 0 1 1 1 0 0 0 Rc
	opcd(eieio),	//eieio 0 1 1 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 1 0 1 1 0 0
	opcd(sthbrx),	//sthbrx 0 1 1 1 1 1 S A B 1 1 1 0 0 1 0 1 1 0 0
	opcd(extshx),	//extshx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 0 1 1 0 1 0 Rc
	opcd(extsbx),	//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
	opcd(icbi),	//icbi 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 0 1 0 1 1 0 0
	opcd(stfiwx),	//stfiwx 0 1 1 1 1 1 S A B 1 1 1 1 0 1 0 1 1 1 0
	opcd(dcbz),	//dcbz 0 1 1 1 1 1 0 0 0 0 0 A B 1 1 1 1 1 1 0 1 1 0 0
	opcd(lwz),	//lwz 1 0 0 0 0 0 D A d
	opcd(lwzu),	//lwzu 1 0 0 0 0 1 D A d
	opcd(lbz),	//lbz 1 0 0 0 1 0 D A d
	opcd(lbzu),	//lbzu 1 0 0 0 1 1 D A d
	opcd(stw),	//stw 1 0 0 1 0 0 S A d
	opcd(stwu),	//stwu 1 0 0 1 0 1 S A d
	opcd(stb),	//stb 1 0 0 1 1 0 S A d
	opcd(stbu),	//stbu 1 0 0 1 1 1 S A d
	opcd(lhz),	//lhz 1 0 1 0 0 0 D A d
	opcd(lhzu),	//lhzu 1 0 1 0 0 1 D A d
	opcd(lha),	//lha 1 0 1 0 1 0 D A d
	opcd(lhau),	//lhau 1 0 1 0 1 1 D A d
	opcd(sth),	//sth 1 0 1 1 0 0 S A d
	opcd(sthu),	//sthu 1 0 1 1 0 1 S A d
	opcd(lmw),	//lmw 1 0 1 1 1 0 D A d
	opcd(stmw),	//stmw 1 0 1 1 1 1 S A d
	opcd(lfs),	//lfs 1 1 0 0 0 0 D A d
	opcd(lfsu),	//lfsu 1 1 0 0 0 1 D A d
	opcd(lfd),	//lfd 1 1 0 0 1 0 D A d
	opcd(lfdu),	//lfdu 1 1 0 0 1 1 D A d
	opcd(stfs),	//stfs 1 1 0 1 0 0 S A d
	opcd(stfsu),	//stfsu 1 1 0 1 0 1 S A d
	opcd(stfd),	//stfd 1 1 0 1 1 0 S A d
	opcd(stfdu),	//stfdu 1 1 0 1 1 1 S A d
	opcd(psq_l),	//psq_l 1 1 1 0 0 0 D A w i d12
	opcd(psq_lu),	//psq_lu 1 1 1 0 0 1 D A w i d12
	opcd(fdivsx),	//fdivsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd(fsubsx),	//fsubsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd(faddsx),	//faddsx 1 1 1 0 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd(fresx),	//fresx 1 1 1 0 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 0 0 Rc
	opcd(fmulsx),	//fmulsx 1 1 1 0 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	opcd(fmsubsx),	//fmsubsx 1 1 1 0 1 1 D A B C 1 1 1 0 0 Rc
	opcd(fmaddsx),	//fmaddsx 1 1 1 0 1 1 D A B C 1 1 1 0 1 Rc
	opcd(fnmsubsx),	//fnmsubsx 1 1 1 0 1 1 D A B C 1 1 1 1 0 Rc
	opcd(fnmaddsx),	//fnmaddsx 1 1 1 0 1 1 D A B C 1 1 1 1 1 Rc
	opcd(psq_st),	//psq_st 1 1 1 1 0 0 S A w i d12
	opcd(psq_stu),	//psq_stu 1 1 1 1 0 1 S A w i d12
	opcd(fcmpu),	//fcmpu 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 0 0 0 0 0 0 0
	opcd(frspx),	//frspx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 0 0 Rc
	opcd(fctiwx),	//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
	opcd(fctiwzx),	//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
	opcd(fdivx),	//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
	opcd(fsubx),	//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
	opcd(faddx),	//faddx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 1 Rc
	opcd(fselx),	//fselx 1 1 1 1 1 1 D A B C 1 0 1 1 1 Rc
	opcd(fmulx),	//fmulx 1 1 1 1 1 1 D A 0 0 0 0 0 C 1 1 0 0 1 Rc
	opcd(frsqrtex),	//frsqrtex 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 1 1 0 1 0 Rc
	opcd(fmsubx),	//fmsubx 1 1 1 1 1 1 D A B C 1 1 1 0 0 Rc
	opcd(fmaddx),	//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
	opcd(fnmsubx),	//fnmsubx 1 1 1 1 1 1 D A B C 1 1 1 1 0 Rc
	opcd(fnmaddx),	//fnmaddx 1 1 1 1 1 1 D A B C 1 1 1 1 1 Rc
	opcd(fcmpo),	//fcmpo 1 1 1 1 1 1 crfD 0 0 A B 0 0 0 0 1 0 0 0 0 0 0
	opcd(mtfsb1x),	//mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
	opcd(fnegx),	//fnegx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 1 0 1 0 0 0 Rc
	opcd(mcrfs),	//mcrfs 1 1 1 1 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0
	opcd(mtfsb0x),	//mtfsb0x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 1 1 0 Rc
	opcd(fmrx),	//fmrx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 1 0 0 1 0 0 0 Rc
	opcd(mtfsfix),	//mtfsfix 1 1 1 1 1 1 crfD 0 0 0 0 0 0 0 IMM 0 0 0 1 0 0 0 0 1 1 0 Rc
	opcd(fnabsx),	//fnabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 1 0 0 0 1 0 0 0 Rc
	opcd(fabsx),	//fabsx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 1 0 0 0 0 1 0 0 0 Rc
	opcd(mffsx),	//mffsx 1 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 0 0 1 1 1 Rc
	opcd(mtfsfx),	//mtfsfx 1 1 1 1 1 1 0 FM 0 B 1 0 1 1 0 0 0 1 1 1 Rc
//Generated by nullGC Opcode Helper/Verifyer v 1.0.0
};
#undef op

extern cpu_opcode_entry cpu_opcode_list[];