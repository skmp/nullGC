#include "cpu_ops.h"
#include "regs.h"
#include "gc/mem/mem.h"

#define cpu_op(opname) void cpu_opcode_##opname(u32 op)


//complex ehh ?
#define OPCODE_FIELD(bit,sz) ((op>>(31-(bit+sz-1))) & ((1<<sz)-1))

//opcode fields
#define ofA ( OPCODE_FIELD(11,5) )
#define ofC ( OPCODE_FIELD(21,5) )
#define ofB ( OPCODE_FIELD(16,5) )
#define ofD ( OPCODE_FIELD(6,5) )
#define ofS ofD
#define ofSIMM16 ( OPCODE_FIELD(16,16) )
#define ofUIMM16 ( OPCODE_FIELD(16,16) )

//faster way to get em ...
#define simm16 ((s16)op)
#define uimm16 ((u16)op)

#define ofBO ofD
#define ofBI ofA
#define ofBD (uimm16&0xFFFC)

#define ofcrfD ( OPCODE_FIELD(6,3) )
#define ofcrfS ( OPCODE_FIELD(11,3) )

#define ofcrbD ( OPCODE_FIELD(6,5) )
#define ofcrbA ( OPCODE_FIELD(11,5) )
#define ofcrbB ( OPCODE_FIELD(16,5) )

#define ofLI ( OPCODE_FIELD(6,24)<<2 )

#define ofRc ( OPCODE_FIELD(31,1) )
#define ofOE ( OPCODE_FIELD(21,1) )
#define ofME ( OPCODE_FIELD(26,5) )
#define ofMB ( OPCODE_FIELD(21,5) )
#define ofSH ( OPCODE_FIELD(16,5) )

#define ofLK ( OPCODE_FIELD(31,1) )
#define ofAA ( OPCODE_FIELD(30,1) )

#define d simm16

#define ra  (gpr[ofA])
#define ra0 (ofA==0?0:ra)
#define rb  (gpr[ofB])
#define rd  (gpr[ofD])
#define rs  (gpr[ofS])

#define rmem32u(to,rbase) to=ReadMem32((rbase))
#define rmem32ubi(to,rbase,s_offset) to=ReadMem32((rbase)+(s_offset))

#define rmem16u(to,rbase) to=ReadMem16((rbase))
#define rmem16ubi(to,rbase,s_offset) to=ReadMem16((rbase)+(s_offset))

#define rmem8u(to,rbase) to=ReadMem8((rbase))
#define rmem8ubi(to,rbase,s_offset) to=ReadMem8((rbase)+(s_offset))

#define wmem32u(rbase,data)			    WriteMem32(rbase,data)
#define wmem32ubi(rbase,s_offset,data) WriteMem32((rbase)+(s_offset),data)

#define wmem16u(rbase,data)			    WriteMem16(rbase,data)
#define wmem16ubi(rbase,s_offset,data) WriteMem16((rbase)+(s_offset),data)


#define wmem8u(rbase,data)			    WriteMem8(rbase,data)
#define wmem8ubi(rbase,s_offset,data) WriteMem8((rbase)+(s_offset),data)

//64 bit , lfd/stfd/psq later
#define rmem64u(to,rbase) to=ReadMem64((rbase))
#define wmem64u(rbase,data)			    WriteMem64(rbase,data)

#define sx(X,n)					((s32)((X) << (32 - (n))) >> (32 - (n)))
#define sx8(x)					((u32)(s32)(s8)(u8) x)
#define sx16(x)					((u32)(s32)(s16)(u16) x)

#define zx8(x)					((u32)(u8) x)
#define zx16(x)					((u32)(u16) x)



extern std::atomic<bool> b_cpu_run;
void int_cpu_end_timeslice();
//helper functions
//logs once per opcode name , then stops the cpu (used to block on getchar)
void i_nimp(const char* text,u32 op)
{
	static const char* seen[256];
	static u32 seen_cnt;
	bool found=false;
	for (u32 i=0;i<seen_cnt;i++)
	{
		if (strcmp(seen[i],text)==0)
			found=true;
	}
	if (!found)
	{
		if (seen_cnt<256)
			seen[seen_cnt++]=text;
		printf("%s : 0x%X @ 0x%X not implemented\n",text,op,pc);
	}
	b_cpu_run=false;
	int_cpu_end_timeslice();
}

INLINE void cr_cr0( u32 x )
{
	if ((s32)x<0)
		cr[0].bit0=1;
	else
		cr[0].bit0=0;

	if ((s32)x>0)
		cr[0].bit1=1;
	else
		cr[0].bit1=0;

	if (x==0)
		cr[0].bit2=1;
	else
		cr[0].bit2=0;

	cr[0].bit3= xer.so;

}

INLINE void cr_uint( u32 x, u32 y, u32 b )
{
	/*
	ireg.CR = ( ireg.CR & ~( 0xF0000000 >> ( 4 * B ) ) );

	if( x < y ) ireg.CR |= ( 0x80000000 >> ( 4 * B ) );
	else if( x > y ) ireg.CR |= ( BIT_1 >> ( 4 * B ) );
	else if( x == y ) ireg.CR |= ( BIT_2 >> ( 4 * B ) );

	if( XER_SO ) ireg.CR |= ( BIT_3 >> ( 4 * B ) );
	*/
	
	if (x < y)
		cr[b].bit0=1;
	else
		cr[b].bit0=0;

	if (x > y)
		cr[b].bit1=1;
	else
		cr[b].bit1=0;

	if (x == y)
		cr[b].bit2=1;
	else
		cr[b].bit2=0;

	cr[b].bit3= xer.so;
}

INLINE void cr_sint( s32 x, s32 y, u32 b )
{
	/*
	u8 shift = 4 * ( B & 7 );
	ireg.CR = ( ireg.CR & ~( 0xF0000000 >> shift ) );

	if( x < y ) ireg.CR |= ( 0x80000000 >> shift );
	else if( x > y ) ireg.CR |= ( BIT_1 >> shift );
	else if( x == y ) ireg.CR |= ( BIT_2 >> shift );

	if( XER_SO ) ireg.CR |= ( BIT_3 >> shift );
	*/

	if (x < y)
		cr[b].bit0=1;
	else
		cr[b].bit0=0;

	if (x > y)
		cr[b].bit1=1;
	else
		cr[b].bit1=0;

	if (x == y)
		cr[b].bit2=1;
	else
		cr[b].bit2=0;

	cr[b].bit3= xer.so;
}

INLINE void cr_float( f64 x, f64 y, u32 b )
{
	ngc_log("Not implemented/not working");
	/*
	u8 shift = 4 * ( B & 7 );
	ireg.CR = ( ireg.CR & ~( 0xF0000000 >> shift ) );

	if( x < y ) ireg.CR |= ( BIT_0 >> shift );
	else if( (f64) x > y ) ireg.CR |= ( BIT_1 >> shift );
	else if( (f64) x == y ) ireg.CR |= ( BIT_2 >> shift );

	if( XER_SO ) ireg.CR |= ( BIT_3 >> shift );
	*/
}

INLINE void cr_cr1(f64 x)
{
	ngc_log("Not implemented/not working");
	//ireg.CR = ( ireg.CR & 0xF0FFFFFF ) | FPSCR_FX | FPSCR_FEX | FPSCR_VX | FPSCR_OX;
}
INLINE void cr_cr1(f32 x)
{
	ngc_log("Not implemented/not working");
	//ireg.CR = ( ireg.CR & 0xF0FFFFFF ) | FPSCR_FX | FPSCR_FEX | FPSCR_VX | FPSCR_OX;
}

INLINE void xer_SoOv( u32 ov,u32 nv )
{
	ngc_log("Not implemented/not working");
	ov^=nv;
	if( (ov>>31)!=0 ) 
	{
		// Set Overflow Bit
		xer.ov=1;
		// Set Summary Bit
		xer.so=1;
	}else
	{
		// Reset Overflow Bit
		xer.ov=0;
	}
	
}

INLINE void xer_carry(u32 _a, u32 _b, u32 _c)
{	
	if ((_a + _b) < _a) {
		xer.ca=1;
		return;
	}
	if ((_a + _b + _c) < _c) 
	{
		xer.ca=1;
		return;
	}

	xer.ca=0;
}



INLINE bool branch_cond(u32 BO,u32 cc)
{
	//we ingore the sugestion bit for now
	switch(BO>>1)
	{
		//0000 y Decrement the CTR, then branch if the decremented CTR 0 and the condition is FALSE.
		case 0:
			ctr--;
			return (cc == 0) && (ctr!=0);

		//0001 y Decrement the CTR, then branch if the decremented CTR = 0 and the condition is FALSE.
		case 1:
			ctr--;
			return (cc == 0) && (ctr==0);

		//001z y Branch if the condition is FALSE.
		case 2:
		case 3:
			return cc==0;

		//0100 y Decrement the CTR, then branch if the decremented CTR 0 and the condition is TRUE.
		case 4:
			ctr--;
			return (cc != 0) && (ctr!=0);

		//0101 y Decrement the CTR, then branch if the decremented CTR = 0 and the condition is TRUE.
		case 5:
			ctr--;
			return (cc != 0) && (ctr==0);
		
		//011z y Branch if the condition is TRUE.
		case 6:
		case 7:
			return cc!=0;

		//1z00 y Decrement the CTR, then branch if the decremented CTR 0.
		case 8:
		case 12:
			ctr--;
			return  (ctr!=0);

		//1z01 y Decrement the CTR, then branch if the decremented CTR = 0.
		case 9:
		case 13:
			ctr--;
			return  (ctr!=0);
		
		//1z1z z Branch always.
		case 10:
		case 11:
		case 14:
		case 15:
			return true;
	}

	ngc_log("Mut not come here");
	return false;
}

cpu_op(i_nimp)
{
	i_nimp("Unkwon opcode",op);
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
	//i_nimp("mulli", op);
	//TODO : Check me
	rd = (u32)(((s32)ra) * simm16);//	RRD = (s32)RRA * SIMM;
}

//subfic 0 0 1 0 0 0 D A SIMM
cpu_op(subfic)
{
	//i_nimp("subfic", op);
	//TODO : Check this
	xer_carry(~ra , (simm16 + 1), 0);
	rd = simm16 -ra;
}

//cmpli 0 0 1 0 1 0 crfD 0 L A UIMM
cpu_op(cmpli)
{
	//i_nimp("cmpli", op);
	//TODO : Check this
	u32 crfD=ofcrfD;
	cr_uint(ra, uimm16, crfD );
}

//cmpi 0 0 1 0 1 1 crfD 0 L A SIMM
cpu_op(cmpi)
{
	//i_nimp("cmpi", op);
	//TODO : Check this
	u32 crfD=ofcrfD;
	cr_sint((s32)ra, simm16, crfD );
}

//addic 0 0 1 1 0 0 D A SIMM
cpu_op(addic)
{
	//i_nimp("addic", op);
	xer_carry(ra,simm16,0);
	ra=ra+simm16;
}

//addic. 0 0 1 1 0 1 D A SIMM
cpu_op(addic_dot)
{
	//i_nimp("addic.", op);
	s16 si = simm16;
	xer_carry(ra, si, 0);
	rd = ra + si;
	cr_cr0(rd);
}

//addi 0 0 1 1 1 0 D A SIMM
cpu_op(addi)
{
	//i_nimp("addi", op);
	//todo : check this
	rd=ra0+simm16;
}

//addis 0 0 1 1 1 1 D A SIMM
cpu_op(addis)	//checked
{
	//TODO : check
	rd=ra0+(simm16<<16);
}

//bcx 0 1 0 0 0 0 BO BI BD AA LK
cpu_op(bcx)
{
	//i_nimp("bcx", op);
	u32 bi=ofBI;
	u32 bo=ofBO;

	if (branch_cond(bo,cr_bit(bi)))
	{
		if (ofLK)
		{
			lr=pc+4;
		}

		s32 disp=sx16(ofBD);

		if (ofAA)
			pc = disp - 4;
		else
			pc += disp - 4;
	}
}

//sc 0 1 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0
cpu_op(sc)
{
	i_nimp("sc", op);
}

//bx 0 1 0 0 1 0 LI AA LK
cpu_op(bx)//checked
{
	//TODO : Check this
	//i_nimp("bx", op);
	if (ofLK)
	{
		lr=pc+4;
	}

	s32 disp=sx(ofLI, 26);

	if (ofAA)
		pc = disp - 4;
	else
		pc +=  disp- 4;
}

//mcrf 0 1 0 0 1 1 crfD 0 0 crfS 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0
cpu_op(mcrf)
{
	//i_nimp("mcrf", op);
	u32 D=ofcrfD;
	u32 S=ofcrfS;

	cr[D]=cr[S];
}

//bclrx 0 1 0 0 1 1 BO BI 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 LK
cpu_op(bclrx)
{
	//i_nimp("bclrx", op);
	//TODO : Check this
	u32 bo=ofBO;
	u32 bi=ofBI;

	if (branch_cond(bo,cr_bit(bi)))
	{
		u32 lr_d= lr & 0xFFFFFFFC;
		if (ofLK)
		{
			lr=pc+4;
		}
		pc = lr_d - 4;
	}
}

//crnor 0 1 0 0 1 1 crbD crbA crbB 0 0 0 0 1 0 0 0 0 1 0
cpu_op(crnor)
{
	//i_nimp("crnor", op);
	u32 D=ofcrbD;
	u32 A=ofcrbA;
	u32 B=ofcrbB;

	cr_bit(D)= 1 - (cr_bit(A) | cr_bit(B));
}

//rfi 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 1 0 0 1 0 0
cpu_op(rfi)
{
	i_nimp("rfi", op);
}

//crandc 0 1 0 0 1 1 crbD crbA crbB 0 0 1 0 0 0 0 0 0 1 0
cpu_op(crandc)
{
	//i_nimp("crandc", op);
	u32 D=ofcrbD;
	u32 A=ofcrbA;
	u32 B=ofcrbB;

	cr_bit(D)= cr_bit(A) & (1-cr_bit(B));
}

//isync 0 1 0 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 0 1 1 0 0
cpu_op(isync)
{
	i_nimp("isync", op);
}

//crxor 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 0 0 0 0 0 1 0
cpu_op(crxor)
{
	//i_nimp("crxor", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = cr_bit(A) ^ cr_bit(B);
}

//crnand 0 1 0 0 1 1 crbD crbA crbB 0 0 1 1 1 0 0 0 0 1 0
cpu_op(crnand)
{
	//i_nimp("crnand", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = 1 - (cr_bit(A) & cr_bit(B));
}

//crand 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 0 0 0 0 0 1 0
cpu_op(crand)
{
	//i_nimp("crand", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = cr_bit(A) & cr_bit(B);
}

//creqv 0 1 0 0 1 1 crbD crbA crbB 0 1 0 0 1 0 0 0 0 1 0
cpu_op(creqv)
{
	//i_nimp("creqv", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = 1 - (cr_bit(A) ^ cr_bit(B));
}

//crorc 0 1 0 0 1 1 crbD crbA crbB 0 1 1 0 1 0 0 0 0 1 0
cpu_op(crorc)
{
	//i_nimp("crorc", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = cr_bit(A) | (1 - cr_bit(B));
}

//cror 0 1 0 0 1 1 crbD crbA crbB 0 1 1 1 0 0 0 0 0 1 0
cpu_op(cror)
{
	//i_nimp("cror", op);
	u32 D=ofcrbD;
	u32 B=ofcrbB;
	u32 A=ofcrbA;

	cr_bit(D) = cr_bit(A) | cr_bit(B);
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

extern u32 RotMask[32][32];
//y==0 shifts by 32 , UB (phase 2)
u32 rotl(u32 x, u32 y)
{
	return ( x << y ) | ( x >> ( 32 - y ) );
}


//rlwinmx 0 1 0 1 0 1 S A SH MB ME Rc
cpu_op(rlwinmx)
{
	//i_nimp("rlwinmx", op);
	u32 mb=ofMB;
	u32 me=ofME;
	u32 sh=ofSH;

	u32 m = RotMask[ mb ][ me ];
	u32 r = rotl( rs, sh );

	ra = r & m;

	if(ofRc)
		cr_cr0( ra );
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

//rA <- (rS) | (UIMM || (16)0)
//oris 0 1 1 0 0 1 S A UIMM
cpu_op(oris)	//checked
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
	//i_nimp("xoris", op);
	ra=rs ^ (uimm16<<16);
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
	//i_nimp("cmp", op);
	//TODO : Check this kthx
	u32 crfD=ofcrfD;

	cr_sint((s32)ra, (s32)rb, crfD);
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
	//i_nimp("lwzx", op);
	//TODO : Check this
	//read to rd , DWORD[ra+rb]
	rmem32ubi(rd,ra0,rb);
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
	//i_nimp("subfx", op);
	//TODO : Check
	u32 ov= rb;
	rd = rb - ra;

	if(ofOE) 
		xer_SoOv( ov,rd );

	if(ofRc) 
		cr_cr0( rd );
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
	//i_nimp("mulhwx", op);
	s64 temp = (s64)ra * (s64)rb;
	//RRD = (u32)( temp >> 32 );
	rd=(u32) (temp>>32);
	if(ofRc)
		cr_cr0( rd );
}

//mfmsr 0 1 1 1 1 1 D 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 1 0 0 1 1 0
cpu_op(mfmsr)
{
	//i_nimp("mfmsr", op);
	//TODO : Check
	rd=msr.full;
}

//dcbf 0 1 1 1 1 1 0 0 0 0 0 A B 0 0 0 1 0 1 0 1 1 0 0
cpu_op(dcbf)
{
	i_nimp("dcbf", op);
}

//lbzx 0 1 1 1 1 1 D A B 0 0 0 1 0 1 0 1 1 1 0
cpu_op(lbzx)
{
	//i_nimp("lbzx", op);
	//if rA = 0
	//then b ¬ 0
	//else b ¬ (rA)
	//EA ¬ b + (rB)
	u32 ea=ra0+d;

	//rD ¬ (24)0 || MEM(EA, 1)
	u32 D=ofD;
	rmem8u(gpr[D],ea);
}

//negx 0 1 1 1 1 1 D A 0 0 0 0 0 OE 0 0 1 1 0 1 0 0 0 Rc
cpu_op(negx)
{
	i_nimp("negx", op);
	/*u32 ov = ra;
	rd=-ra;
	
	if(ofOE) 
		xer_SoOv( ov,rd );

	if(ofRc) 
		cr_cr0( rd );*/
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
	//i_nimp("subfex", op);
	u32 ca = xer.ca;
	xer_carry(~ra, rb, ca);

	rd = ~ra + rb + ca;

	if(ofOE) 
		xer_SoOv(ra,rd);

	if(ofRc)
		cr_cr0(rd);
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
	//i_nimp("mtmsr", op);
	//TODO : Check
	msr.full=rs;
}

//stwcx. 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 0 1
cpu_op(stwcx_dot)
{
	i_nimp("stwcx.", op);
}

//stwx 0 1 1 1 1 1 S A B 0 0 1 0 0 1 0 1 1 1 0
cpu_op(stwx)
{
	//i_nimp("stwx", op);
	//TODO : Check this
	wmem32ubi(ra0,rb,rs);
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
	//i_nimp("addzex", op);
	u8 ca = xer.ca;
	xer_carry(ra, ca, 0);
	
	rd = ra + ca;

	if (ofOE)
		xer_SoOv(0,ra);

	if(ofRc)
		cr_cr0(rd);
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
	//i_nimp("mullwx", op);
	rd = (u32)( (s32)ra * (s32)rb );

	if (ofOE)
		xer_SoOv(0,rd);

	if(ofRc) 
		cr_cr0( rd );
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
	//i_nimp("addx", op);
	//TODO : Check this

	u32 ov=ra;
	rd=ra+rb;
	
	if(ofOE) 
		xer_SoOv(ov,rd);

	if(ofRc) 
		cr_cr0(rd);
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
	//i_nimp("xorx", op);
	ra = rs ^ rb;
	if(ofRc)
		cr_cr0( ra );
}

//mfspr 0 1 1 1 1 1 D spr 0 1 0 1 0 1 0 0 1 1 0
cpu_op(mfspr)//checked
{
	//ngc_log("Not implemented");
	//i_nimp("mfspr", op);
	u32 reg = ((ofB << 5) | ofA);

	switch(reg)
	{
		case SPR_XER:
			rd=get_xer();
			ngc_log("XER read");
			break;

		default:
			rd = spr[reg];
			break;

	}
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
	//i_nimp("orx", op);
	//TODO : Check this
	ra=rs|rb;
	if (ofRc)
		cr_cr0(ra);
	//	RRA = RRS | RRB;
	//if(RC) Gekko_CalculateCr0( RRA );

}

//divwux 0 1 1 1 1 1 D A B OE 1 1 1 0 0 1 0 1 1 Rc
cpu_op(divwux)
{
	i_nimp("divwux", op);
}

//mtspr 0 1 1 1 1 1 S spr 0 1 1 1 0 1 0 0 1 1 0
cpu_op(mtspr)	//checked
{
	//i_nimp("mtspr", op);
	//ngc_log("Not implemented");
	u32 reg = ((ofB << 5) | ofA);

	spr[reg]=rs;

	switch(reg)
	{
		case SPR_XER:
			set_xer(rs);
			ngc_log("XER write");
			break;

		case SPR_DMAL:
			ngc_log("SPR_DMAL write");
			break;
	}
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
	//i_nimp("divwx", op);
	s32 rra = (s32)ra, rrb = (s32)((rb)?(rb):1);
	
	//INT_MIN/-1 traps on x86 hosts , gekko result for this and /0 is phase 2
	if (rra==(s32)0x80000000 && rrb==-1)
		rd = 0x80000000;
	else
		rd = (u32)(s32)(rra / rrb);

	if (ofOE)
		xer_SoOv(0,rd);

	if(ofRc)
		cr_cr0(rd);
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
	/*
	u32 S=ofS;
	u32 A=ofA;
	u32 B=ofB;

	f32 data =(f32) fpr[S].sd;

	u32 ea=ra0+rs;
	wmem32u(ea,*(u32 *)&data);
	*/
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
	//i_nimp("srawix", op);
	//TODO : CHECK X2

	u32 sh = ofSH, mask = 0x80000000;
	u32 ra_temp;
	if( sh == 0 ) 
	{ 
		ra_temp = rs; 
		xer.ca=0; 
	}
    else
    {
        ra_temp = rs >> sh;

		if(rs & 0x80000000)
		{
			for(u32 i = 0; i < sh; i++)
			{
				ra_temp |= mask;
				mask >>= 1;
			}
		}

		if((s32)rs < 0 && (rs << (32 - sh)) != 0) 
			xer.ca=1; 
		else 
			xer.ca=0;
    }

	ra = ra_temp;

    if(ofRc) 
		cr_cr0(ra_temp);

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
	//i_nimp("extshx", op);
	//TODO : Check this
	//RRA = EXTS16(RRS);
	//if(RC) Gekko_CalculateCr0(RRA);
	ra = sx16(rs);
	if (ofRc)
		cr_cr0(ra);
}

//extsbx 0 1 1 1 1 1 S A 0 0 0 0 0 1 1 1 0 1 1 1 0 1 0 Rc
cpu_op(extsbx)
{
	//i_nimp("extsbx", op);
	ra = sx8(rs);
	if(ofRc) 
		cr_cr0(ra);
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
cpu_op(lwz)//checked
{
	//TODO : check
	//i_nimp("lwz", op);
	rmem32ubi(rd,ra0,d);
}

//lwzu 1 0 0 0 0 1 D A d
cpu_op(lwzu)
{
	i_nimp("lwzu", op);
}

//lbz 1 0 0 0 1 0 D A d
cpu_op(lbz)
{
	//i_nimp("lbz", op);
	//TODO : Check that kthx
	rmem8ubi(rd,ra0,d); //RRD = (rA) ? GekkoRead8( RRA + D0 ) : GekkoRead8( D0 );
}

//lbzu 1 0 0 0 1 1 D A d
cpu_op(lbzu)
{
	i_nimp("lbzu", op);
}

//stw 1 0 0 1 0 0 S A d
cpu_op(stw)//checked
{
	//i_nimp("stw", op);
	//TODO : check
	wmem32ubi(ra0,d,rs);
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
	//i_nimp("stb", op);
	//TODO : Check this
	wmem8ubi(ra0,d,rs);
	//if(rA) GekkoWrite8( RRA + D0, RRS );
	//else GekkoWrite8( D0, RRS );
}

//stbu 1 0 0 1 1 1 S A d
cpu_op(stbu)
{
	i_nimp("stbu", op);
}

//lhz 1 0 1 0 0 0 D A d
cpu_op(lhz)
{
	//i_nimp("lhz", op);
	//TODO : CHECK me ;)
	rmem16ubi(rd,ra0,simm16);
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
	//i_nimp("sth", op);
	//TODO : CHECK
	wmem16ubi(ra0,simm16,rs);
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
	//i_nimp("lfs", op);
	u32 ea=ra0+d;
	u32 D=ofD;

	if (HID2.PSE==0)
	{
		rmem32u(fpr[D].ps0_hex,ea);
		fpr[D].sd=(double)fpr[D].ps0;
	}
	else
	{
		rmem32u(fpr[D].ps0_hex,ea);
		fpr[D].ps1_hex=fpr[D].ps0_hex;
	}
}

//lfsu 1 1 0 0 0 1 D A d
cpu_op(lfsu)
{
	i_nimp("lfsu", op);
}

//lfd 1 1 0 0 1 0 D A d
cpu_op(lfd)
{
	//i_nimp("lfd", op);
	u32 addr=ra0+d;
	u32 S=ofS;

	//load Hi order bits first (we eventualy swap em around ;) )
	rmem32u(fpr[S].ps1_hex,addr);
	rmem32u(fpr[S].ps0_hex,addr+4);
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
	//i_nimp("stfd", op);
	u32 addr=ra0+d;
	u32 S=ofS;

	//store Hi order bits first (we eventualy swap em around ;) )
	wmem32u(addr,fpr[S].ps1_hex);
	wmem32u(addr+4,fpr[S].ps0_hex);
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
	//i_nimp("fdivsx", op);
	u32 D=ofD;
	u32 A=ofA;
	u32 B=ofB;

	//if HID2[PSE] = 0
	if (HID2.PSE==0)
	{
		fpr[D].sd=(f32)(fpr[A].sd/fpr[B].sd);

		if (ofRc)
			cr_cr1(fpr[D].sd);
	}
	else
	{
		fpr[D].ps0=fpr[D].ps1=(f32)(fpr[A].sd/fpr[B].sd);

		if (ofRc)
			cr_cr1(fpr[D].ps0);
	}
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
	//i_nimp("fmulsx", op);

	u32 D=ofD;
	u32 A=ofA;
	u32 C=ofC;

	//if HID2[PSE] = 0
	if (HID2.PSE==0)
	{
		//	then frD ¬ frA * frC
		fpr[D].sd=(f32) (fpr[A].sd*fpr[C].sd);
		if (ofRc)
			cr_cr1(fpr[D].sd);
	}
	else
	{
		fpr[D].ps0=(f32) (fpr[A].sd*fpr[C].sd);
		fpr[D].ps1=fpr[D].ps0;
		//else frD(ps0) ¬ frA(ps0) * frC(ps0)
		//frD(ps1) ¬ frD(ps0)
		if (ofRc)
			cr_cr1(fpr[D].ps0);
	}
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
	//i_nimp("frspx", op);
	u32 D=ofD;
	u32 B=ofB;
	
	if (HID2.PSE==0)
	{
		fpr[D].sd=(f32)fpr[B].sd;
		if (ofRc)
			cr_cr1( fpr[D].sd);
	}
	else
	{
		fpr[D].ps0=(f32)fpr[B].sd;
		//fpr[D].ps1 is undefined .. should i rand() it ?
		if (ofRc)
			cr_cr1( fpr[D].ps0);
	}
}

//fctiwx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 0 Rc
cpu_op(fctiwx)
{
	i_nimp("fctiwx", op);
}

//fctiwzx 1 1 1 1 1 1 D 0 0 0 0 0 B 0 0 0 0 0 0 1 1 1 1 Rc
cpu_op(fctiwzx)
{
	//i_nimp("fctiwzx", op);
	//?
	u32 D=ofD;
	u32 B=ofD;
	//wrong : B should be ofB , and double->u32 is UB for <0 / out of range (x86 wraps , arm/ppc saturate)
	//phase 2 : truncate w/ ppc saturation (0x7FFFFFFF/0x80000000)
	fpr[D].ps0_hex=(u32)fpr[B].sd;

	if (ofRc)
		cr_cr1(fpr[D].ps0);//wrong
}

//fdivx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 0 1 0 Rc
cpu_op(fdivx)
{
	i_nimp("fdivx", op);
}

//fsubx 1 1 1 1 1 1 D A B 0 0 0 0 0 1 0 1 0 0 Rc
cpu_op(fsubx)
{
	//i_nimp("fsubx", op);
	u32 D=ofD;
	u32 A=ofA;
	u32 B=ofB;
	fpr[D].sd=fpr[A].sd-fpr[B].sd;

	if (ofRc)
		cr_cr1(fpr[D].sd);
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
	//i_nimp("fmsubx", op);
	//frD ¬ [frA * frC] – frB
	u32 D=ofD;
	u32 A=ofA;
	u32 C=ofC;
	u32 B=ofB;

	fpr[D].sd = (fpr[A].sd  *fpr[C].sd ) - fpr[B].sd;

	if (ofRc)
		cr_cr1(fpr[D].sd);
	
}

//fmaddx 1 1 1 1 1 1 D A B C 1 1 1 0 1 Rc
cpu_op(fmaddx)
{
	//i_nimp("fmaddx", op);
	//frD ¬ (frA * frC) + frB
	u32 D=ofD;
	u32 A=ofA;
	u32 C=ofC;
	u32 B=ofB;

	fpr[D].sd = (fpr[A].sd  *fpr[C].sd ) + fpr[B].sd;

	if (ofRc)
		cr_cr1(fpr[D].sd);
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
	//i_nimp("fmrx", op);
	u32 D=ofD;
	
	u32 B=ofB;

	//if HID2[PSE] = 0
	if (HID2.PSE==0)
	{
		fpr[D].sd= fpr[B].sd;

		if (ofRc)
			cr_cr1(fpr[D].sd);
	}
	else
	{
		fpr[D].ps0=fpr[B].ps0;
		
		if (ofRc)
			cr_cr1(fpr[D].ps0);
	}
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

//dispatch table , indexed by gekko_decode() op id
opcode_handlerFP* const cpu_op_table[GOP_COUNT+1]=
{
#define GEKKO_OP(n,d,p,m,k) cpu_opcode_##n,
#include "gekko_ops.inc"
#undef GEKKO_OP
	cpu_opcode_i_nimp
};

const char* const cpu_op_name[GOP_COUNT+1]=
{
#define GEKKO_OP(n,d,p,m,k) d,
#include "gekko_ops.inc"
#undef GEKKO_OP
	"invalid"
};