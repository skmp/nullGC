#include "cpu_ops_int.h"

//oe=1 : xer[ov] set/cleared , xer[so] sticky , then rc=1 cr0 (so copied after the update)
//divw/divwu undefined results (manual) , we pick : divw x/0 and 0x80000000/-1 -> sign of rA spread (0 or -1) ,
//divwu x/0 -> 0 , ov=1 in all of these

//twi 0 0 0 0 1 1 TO A SIMM
cpu_op(twi)
{
	if (trap_cond(ofD, ra, (u32)(s32)simm16))
		exc_program(SRR1_PROG_TRAP);
}

//mulli 0 0 0 1 1 1 D A SIMM
cpu_op(mulli)
{
	//low 32 bits are the same signed or not , u32 avoids the signed overflow ub
	rd = ra * (u32)(s32)simm16;
}

//subfic 0 0 1 0 0 0 D A SIMM
cpu_op(subfic)
{
	rd = add_ca(~ra, (u32)(s32)simm16, 1);
}

//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
//L is ignored (32 bit part)
cpu_op(cmpli)
{
	cr_uint(ra, uimm16, ofcrfD);
}

//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
cpu_op(cmpi)
{
	cr_sint((s32)ra, simm16, ofcrfD);
}

//addic 0 0 1 1 0 0 D A SIMM
cpu_op(addic)
{
	rd = add_ca(ra, (u32)(s32)simm16, 0);
}

//addic. 0 0 1 1 0 1 D A SIMM
cpu_op(addic_dot)
{
	rd = add_ca(ra, (u32)(s32)simm16, 0);
	cr_cr0(rd);
}

//addi 0 0 1 1 1 0 D A SIMM
cpu_op(addi)
{
	rd = ra0 + (u32)(s32)simm16;
}

//addis 0 0 1 1 1 1 D A SIMM
cpu_op(addis)
{
	rd = ra0 + ((u32)uimm16 << 16);
}

//rlwimix 0 1 0 1 0 0 S A SH MB ME Rc
cpu_op(rlwimix)
{
	u32 m = RotMask[ofMB][ofME];
	ra = (rotl(rs, ofSH) & m) | (ra & ~m);
	if (ofRc)
		cr_cr0(ra);
}

//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
cpu_op(rlwinmx)
{
	ra = rotl(rs, ofSH) & RotMask[ofMB][ofME];
	if (ofRc)
		cr_cr0(ra);
}

//rlwnmx 0 1 0 1 1 1 S A B MB ME Rc
cpu_op(rlwnmx)
{
	ra = rotl(rs, rb & 31) & RotMask[ofMB][ofME];
	if (ofRc)
		cr_cr0(ra);
}

//ori 0 1 1 0 0 0 S A UIMM
cpu_op(ori)
{
	ra = rs | uimm16;
}

//oris 0 1 1 0 0 1 S A UIMM
cpu_op(oris)
{
	ra = rs | ((u32)uimm16 << 16);
}

//xori 0 1 1 0 1 0 S A UIMM
cpu_op(xori)
{
	ra = rs ^ uimm16;
}

//xoris 0 1 1 0 1 1 S A UIMM
cpu_op(xoris)
{
	ra = rs ^ ((u32)uimm16 << 16);
}

//andi. 0 1 1 1 0 0 S A UIMM
cpu_op(andi_dot)
{
	ra = rs & uimm16;
	cr_cr0(ra);
}

//andis. 0 1 1 1 0 1 S A UIMM
cpu_op(andis_dot)
{
	ra = rs & ((u32)uimm16 << 16);
	cr_cr0(ra);
}

//cmp 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 0 0 0 0 0 0 0
cpu_op(cmp)
{
	cr_sint((s32)ra, (s32)rb, ofcrfD);
}

//tw 0 1 1 1 1 1 TO A B 0 0 0 0 0 0 0 1 0 0 0
cpu_op(tw)
{
	if (trap_cond(ofD, ra, rb))
		exc_program(SRR1_PROG_TRAP);
}

//subfcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 0 0 Rc
cpu_op(subfcx)
{
	u32 a = ~ra, b = rb;
	u32 r = add_ca(a, b, 1);
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//addcx 0 1 1 1 1 1 D A B OE 0 0 0 0 0 1 0 1 0 Rc
cpu_op(addcx)
{
	u32 a = ra, b = rb;
	u32 r = add_ca(a, b, 0);
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//mulhwux 0 1 1 1 1 1 D A B 0 0 0 0 0 0 1 0 1 1 Rc
cpu_op(mulhwux)
{
	rd = (u32)(((u64)ra * rb) >> 32);
	if (ofRc)
		cr_cr0(rd);
}

//slwx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 0 0 0 Rc
//6 bit shift count , 32..63 give 0
cpu_op(slwx)
{
	u32 n = rb & 63;
	ra = n > 31 ? 0 : rs << n;
	if (ofRc)
		cr_cr0(ra);
}

//cntlzwx 0 1 1 1 1 1 S A 0 0 0 0 0 0 0 0 0 0 1 1 0 1 0 Rc
cpu_op(cntlzwx)
{
	ra = cntlz32(rs);
	if (ofRc)
		cr_cr0(ra);
}

//andx 0 1 1 1 1 1 S A B 0 0 0 0 0 1 1 1 0 0 Rc
cpu_op(andx)
{
	ra = rs & rb;
	if (ofRc)
		cr_cr0(ra);
}

//cmpl 0 1 1 1 1 1 crfD 0 L A B 0 0 0 0 1 0 0 0 0 0 0
cpu_op(cmpl)
{
	cr_uint(ra, rb, ofcrfD);
}

//subfx 0 1 1 1 1 1 D A B OE 0 0 0 1 0 1 0 0 0 Rc
cpu_op(subfx)
{
	u32 a = ~ra, b = rb;
	u32 r = a + b + 1;
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//andcx 0 1 1 1 1 1 S A B 0 0 0 0 1 1 1 1 0 0 Rc
cpu_op(andcx)
{
	ra = rs & ~rb;
	if (ofRc)
		cr_cr0(ra);
}

//mulhwx 0 1 1 1 1 1 D A B 0 0 0 1 0 0 1 0 1 1 Rc
cpu_op(mulhwx)
{
	rd = (u32)((u64)((s64)(s32)ra * (s32)rb) >> 32);
	if (ofRc)
		cr_cr0(rd);
}

//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
//0x80000000 stays 0x80000000 , ov=1
cpu_op(negx)
{
	u32 a = ra;
	rd = 0u - a;
	if (ofOE)
		xer_ov(a == 0x80000000);
	if (ofRc)
		cr_cr0(rd);
}

//norx 0 1 1 1 1 1 S A B 0 0 0 1 1 1 1 1 0 0 Rc
cpu_op(norx)
{
	ra = ~(rs | rb);
	if (ofRc)
		cr_cr0(ra);
}

//subfex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 0 0 Rc
cpu_op(subfex)
{
	u32 a = ~ra, b = rb;
	u32 r = add_ca(a, b, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//addex 0 1 1 1 1 1 D A B OE 0 1 0 0 0 1 0 1 0 Rc
cpu_op(addex)
{
	u32 a = ra, b = rb;
	u32 r = add_ca(a, b, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//subfzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 0 0 Rc
cpu_op(subfzex)
{
	u32 a = ~ra;
	u32 r = add_ca(a, 0, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, 0, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//addzex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 0 0 1 0 1 0 Rc
cpu_op(addzex)
{
	u32 a = ra;
	u32 r = add_ca(a, 0, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, 0, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//subfmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 0 0 Rc
cpu_op(subfmex)
{
	u32 a = ~ra;
	u32 r = add_ca(a, 0xFFFFFFFF, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, 0xFFFFFFFF, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//addmex 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 1 1 1 0 1 0 1 0 Rc
cpu_op(addmex)
{
	u32 a = ra;
	u32 r = add_ca(a, 0xFFFFFFFF, xer.ca);
	if (ofOE)
		xer_ov(ov_add(a, 0xFFFFFFFF, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//mullwx 0 1 1 1 1 1 D A B OE 0 1 1 1 0 1 0 1 1 Rc
//ov when the 64 bit signed product does not fit in 32 bits
cpu_op(mullwx)
{
	s64 p = (s64)(s32)ra * (s32)rb;
	rd = (u32)p;
	if (ofOE)
		xer_ov(p != (s64)(s32)p);
	if (ofRc)
		cr_cr0(rd);
}

//addx 0 1 1 1 1 1 D A B OE 1 0 0 0 0 1 0 1 0 Rc
cpu_op(addx)
{
	u32 a = ra, b = rb;
	u32 r = a + b;
	if (ofOE)
		xer_ov(ov_add(a, b, r));
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//eqvx 0 1 1 1 1 1 S A B 0 1 0 0 0 1 1 1 0 0 Rc
cpu_op(eqvx)
{
	ra = ~(rs ^ rb);
	if (ofRc)
		cr_cr0(ra);
}

//xorx 0 1 1 1 1 1 S A B 0 1 0 0 1 1 1 1 0 0 Rc
cpu_op(xorx)
{
	ra = rs ^ rb;
	if (ofRc)
		cr_cr0(ra);
}

//orcx 0 1 1 1 1 1 S A B 0 1 1 0 0 1 1 1 0 0 Rc
cpu_op(orcx)
{
	ra = rs | ~rb;
	if (ofRc)
		cr_cr0(ra);
}

//orx 0 1 1 1 1 1 S A B 0 1 1 0 1 1 1 1 0 0 Rc
cpu_op(orx)
{
	ra = rs | rb;
	if (ofRc)
		cr_cr0(ra);
}

//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
cpu_op(divwux)
{
	u32 a = ra, b = rb;
	u32 r = b ? a / b : 0;
	if (ofOE)
		xer_ov(b == 0);
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//nandx 0 1 1 1 1 1 S A B 0 1 1 1 0 1 1 1 0 0 Rc
cpu_op(nandx)
{
	ra = ~(rs & rb);
	if (ofRc)
		cr_cr0(ra);
}

//divwx 0 1 1 1 1 1 D A B OE 1 1 1 1 0 1 0 1 1 Rc
cpu_op(divwx)
{
	s32 a = (s32)ra, b = (s32)rb;
	bool bad = b == 0 || (a == (s32)0x80000000 && b == -1);
	u32 r = bad ? (u32)(a >> 31) : (u32)(a / b);
	if (ofOE)
		xer_ov(bad);
	rd = r;
	if (ofRc)
		cr_cr0(r);
}

//srwx 0 1 1 1 1 1 S A B 1 0 0 0 0 1 1 0 0 0 Rc
cpu_op(srwx)
{
	u32 n = rb & 63;
	ra = n > 31 ? 0 : rs >> n;
	if (ofRc)
		cr_cr0(ra);
}

//srawx 0 1 1 1 1 1 S A B 1 1 0 0 0 1 1 0 0 0 Rc
//32..63 give all sign bits , ca = negative and a 1 shifted out
cpu_op(srawx)
{
	u32 n = rb & 63, s = rs;
	if (n > 31)
	{
		ra = (u32)((s32)s >> 31);
		xer.ca = s >> 31;
	}
	else
	{
		ra = (u32)((s32)s >> n);
		xer.ca = (s32)s < 0 && (s & ~(0xFFFFFFFFu << n)) != 0;
	}
	if (ofRc)
		cr_cr0(ra);
}

//srawix 0 1 1 1 1 1 S A SH 1 1 0 0 1 1 1 0 0 0 Rc
cpu_op(srawix)
{
	u32 n = ofSH, s = rs;
	ra = (u32)((s32)s >> n);
	xer.ca = (s32)s < 0 && (s & ~(0xFFFFFFFFu << n)) != 0;
	if (ofRc)
		cr_cr0(ra);
}

//extshx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 0 1 1 0 1 0 Rc
cpu_op(extshx)
{
	ra = sx16(rs);
	if (ofRc)
		cr_cr0(ra);
}

//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
cpu_op(extsbx)
{
	ra = sx8(rs);
	if (ofRc)
		cr_cr0(ra);
}
