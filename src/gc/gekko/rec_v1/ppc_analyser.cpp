#include "ppc_analyser.h"
#include "gc/mem/mem.h"
#include "il/il.h"
#include "gc/gekko/op_list.h"
#include "gc/gekko/spr.h"

BasicBlock* curr_BasicBlock;
#define bb curr_BasicBlock

#undef opcd
#define opcd(opname) dyna_opcode_##opname
#define cpu_op(opname) void fastcall opcd(opname)(u32 op,u32 pc)
#define call_op(funct) funct(opcode,pc)
#define cpu_decode_function(funct) void fastcall funct(u32 opcode,u32 pc)

#define opcode_handlerFP dyna_opcode_handlerFP
typedef void fastcall opcode_handlerFP(u32 op,u32 pc);
extern opcode_handlerFP* opcd(opPtr)[64];

//complex ehh ?
#define OPCODE_FIELD(bit,sz) ((op>>(31-(bit+sz-1))) & ((1<<sz)-1))

//opcode fields
#define ofA ( OPCODE_FIELD(11,5) )
#define ofC ( OPCODE_FIELD(21,5) )
#define ofB ( OPCODE_FIELD(16,5) )
#define ofD ( OPCODE_FIELD(6,5) )
#define ofS ofD
//#define ofSIMM16 ( OPCODE_FIELD(16,16) )
//#define ofUIMM16 ( OPCODE_FIELD(16,16) )

//faster way to get em ...
#define ofSIMM16 ((s16)op)
#define ofUIMM16 ((u16)op)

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

#define RA0 (A==0?0:gpr[A])

il_stream* ilst;

#define gpr gpr_dt
#define cBB curBasBlock_123_11
//x+y
struct GPR_ADD_Expression
{
	ppc_reg		reg_x;

	bool		is_reg_y;
	ppc_reg		reg_y;
	u32			imm_y;
};

//x-y
struct GPR_SUB_Expression
{
	ppc_reg		reg_x;

	bool		is_reg_y;
	ppc_reg		reg_y;
	u32			imm_y;
};

//x^y
struct GPR_XOR_Expression
{
	ppc_reg		reg_x;

	bool		is_reg_y;
	ppc_reg		reg_y;
	u32			imm_y;
};

//x|y
struct GPR_OR_Expression
{
	ppc_reg		reg_x;

	bool		is_reg_y;
	ppc_reg		reg_y;
	u32			imm_y;
};

il_ft flag_state;
//register struct :D:D (omg wtf..)
struct gpr_reg
{
	public:
	ppc_reg regid;

	//MOVS
	void operator=(const u32 constv)
    {
		ilst->mov(regid,constv,flag_state);
    }
	void operator=(const gpr_reg& reg)
    {
		ilst->mov(regid,reg.regid,flag_state);	
    }
	//SUB
	void operator=(const GPR_SUB_Expression& expr)
    {
		//d=d-y -> d-=y
		//d=x-y -> d=x,d-=y
		if (expr.reg_x!=regid)
		{
			ilst->mov(regid,expr.reg_x,Default);
		}
		if (expr.is_reg_y)
			ilst->sub(regid,expr.reg_y,flag_state);
		else
			ilst->sub(regid,expr.imm_y,flag_state);
    }

	//ADD
	void operator=(const GPR_ADD_Expression& expr)
    {
		//d=d+y -> d+=y
		//d=x+y -> d=x,d+=y
		if (expr.reg_x!=regid)
		{
			ilst->mov(regid,expr.reg_x,Default);
		}
		if (expr.is_reg_y)
			ilst->add(regid,expr.reg_y,flag_state);
		else
			ilst->add(regid,expr.imm_y,flag_state);
    }
	//OR
	void operator=(const GPR_OR_Expression& expr)
    {
		//d=d|y -> d|=y
		//d=x|y -> d=x,d|=y
		if (expr.reg_x!=regid)
		{
			ilst->mov(regid,expr.reg_x,Default);
		}
		if (expr.is_reg_y)
			ilst->or(regid,expr.reg_y,flag_state);
		else
			ilst->or(regid,expr.imm_y,flag_state);
    }
	//XOR
	void operator=(const GPR_XOR_Expression& expr)
    {
		//d=d^y -> d^=y
		//d=x^y -> d=x,d^=y
		if (expr.reg_x!=regid)
		{
			ilst->mov(regid,expr.reg_x,Default);
		}
		if (expr.is_reg_y)
			ilst->xor(regid,expr.reg_y,flag_state);
		else
			ilst->xor(regid,expr.imm_y,flag_state);
    }

	//operator aliases :)
	//MOV
	void operator=(const s32 constv)
    {
		(*this)=(u32)constv;
    }
	//ADD
	GPR_ADD_Expression operator+(gpr_reg& reg_y)
    {
		GPR_ADD_Expression rv;
		rv.reg_x=regid;
		rv.reg_y=reg_y.regid;
		rv.is_reg_y=true;
    }
	GPR_ADD_Expression operator+(u32 imm_y)
    {
		GPR_ADD_Expression rv;
		rv.reg_x=regid;
		rv.imm_y=imm_y;
		rv.is_reg_y=false;

		return rv;
    }
	GPR_ADD_Expression operator+(s32 imm_y)
    {
		return (*this)+(u32)imm_y;
    }

	//OR
	GPR_OR_Expression operator | (u32 imm_y)
    {
		GPR_OR_Expression rv;
		rv.reg_x=regid;
		rv.imm_y=imm_y;
		rv.is_reg_y=false;

		return rv;
    }
	GPR_OR_Expression operator | (gpr_reg& reg_y)
    {
		GPR_OR_Expression rv;
		rv.reg_x=regid;
		rv.reg_y=reg_y.regid;
		rv.is_reg_y=true;

		return rv;
    }
	//XOR
	GPR_XOR_Expression operator ^ (u32 imm_y)
    {
		GPR_XOR_Expression rv;
		rv.reg_x=regid;
		rv.imm_y=imm_y;
		rv.is_reg_y=false;

		return rv;
    }
	GPR_XOR_Expression operator ^ (gpr_reg& reg_y)
    {
		GPR_XOR_Expression rv;
		rv.reg_x=regid;
		rv.reg_y=reg_y.regid;
		rv.is_reg_y=true;

		return rv;
    }
};

gpr_reg gpr_dt[32];

//base parameter can be const or reg
//index parameter can be const or reg 

//readmem(s)
#define rmem8ub(to,base)
#define rmem8ubi(to,base,index)

#define rmem16ub(to,base)
#define rmem16ubi(to,base,index)

#define rmem32ub(to,base)
#define rmem32ubi(to,base,index)

//write mem(s)
#define wmem8ub(base,data)
#define wmem8ubi(base,index,data)

#define wmem16ub(base,data)
#define wmem16ubi(base,index,data)

#define wmem32ub(base,data)
#define wmem32ubi(base,index,data)


BasicBlock* cBB;

#define CPU_TIMESLICE (1000)
#define CPU_BIAS (8)

#define MAX_BLOCK_CYCLES (CPU_TIMESLICE/2)

#define MATCH_OP(op,opid) ((op & cpu_opcode_list[opid].opcode_mask)==cpu_opcode_list[opid].opcode_key)

void ppc_ScanCode_BB(u32 pc , BasicBlock* block)
{
	u32 cycle_count=0;
	block->start=pc;
	while(cycle_count<MAX_BLOCK_CYCLES)
	{
		u32 op=IReadMem32(pc);

		cycle_count+=CPU_BIAS;

		if (MATCH_OP(op,bcctrx_id) || MATCH_OP(op,bclrx_id) || 
			MATCH_OP(op,bcx_id) || MATCH_OP(op,bx_id) || MATCH_OP(op,mtmsr_id) )
		{
			break;
		}
		if (MATCH_OP(op,mtspr_id))
		{
			//check if its a write to mode reg , we need to stop block there....
			u32 reg = ((ofB << 5) | ofA);
			//HID2 , others ?
			if (reg==SPR_HID2)
				break;
		}
		pc+=4;
	}
	
	block->end=pc;
	block->cycles=cycle_count;

	printf("BasicBlock 0x%X to 0x%X , %d opcodes , %d cycles (from ppc_ScanCode_BB)\n",
		block->start,block->end,block->OpcodeCount(),block->cycles);
}
void ppc_AnalyseCode_BB(BasicBlock* block)
{
	u32 start=block->start;
	u32 end = block->end;

	for (u32 pc = start;pc<=end ; pc+=4)
	{
		flag_state=Default;
		u32 opcode = IReadMem32(pc);
		call_op(opcd(opPtr)[opcode>>26]);
	}
	
	ngc_log("Analyse finished !");
}

void anlz_i_nimp(char* text,u32 op,u32 pc)
{
	printf("%s : 0x%X @ 0x%X not implemented\n",text,op,pc);
	ngc_log("press any key to continue");
	getchar();
}



cpu_op(i_nimp)
{
	anlz_i_nimp("Unkwon opcode",op,pc);
	ngc_log("");
}

#define i_nimp(txt,op) anlz_i_nimp(txt,op,pc)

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
	u32 D=ofD;
	u32 A=ofA;

	s32 simm=ofSIMM16;

	if (A==0)
	{
		gpr[D]=simm;
	}
	else
	{
		gpr[D]=gpr[A]+simm;
	}
}

//addis 0 0 1 1 1 1 D A SIMM
cpu_op(addis)
{
	//i_nimp("addis", op);
	u32 D=ofD;
	u32 A=ofA;
	s32 simm=(ofSIMM16)<<16;


	if (A==0)
	{
		gpr[D]=simm;
	}
	else
		gpr[D]=gpr[A]+simm;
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
	//i_nimp("ori", op);
	u32 A=ofA;
	u32 S=ofS;

	u32 uimm=ofUIMM16;

	gpr[A] = gpr[S] | ( uimm );
}

//oris 0 1 1 0 0 1 S A UIMM
cpu_op(oris)
{
	//i_nimp("oris", op);
	u32 A=ofA;
	u32 S=ofS;

	u32 uimm=ofUIMM16<<16;

	gpr[A] = gpr[S] | ( uimm );
}

//xori 0 1 1 0 1 0 S A UIMM
cpu_op(xori)
{
	//i_nimp("xori", op);
	u32 A=ofA;
	u32 S=ofS;

	u32 uimm=ofUIMM16;

	gpr[A] = gpr[S] ^ ( uimm );
}

//xoris 0 1 1 0 1 1 S A UIMM
cpu_op(xoris)
{
	//i_nimp("xoris", op);
	u32 A=ofA;
	u32 S=ofS;

	u32 uimm=ofUIMM16<<16;

	gpr[A] = gpr[S] ^ ( uimm );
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
	//i_nimp("mfmsr", op);
	u32 D=ofD;
	ilst->mov(gpr[D].regid,reg_msr,flag_state);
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
	//i_nimp("mtmsr", op);
	u32 D=ofD;
	ilst->mov(gpr[D].regid,reg_msr,flag_state);
	ilst->call(UpdateMSR);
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
	u32 reg = ((ofB << 5) | ofA);

	//spr[reg]=rs;
	switch(reg)
	{
		case SPR_XER:
			//rd=get_xer();
			ngc_log("XER read");
			break;

		default:
			//rd = spr[reg];
			printf("%d spr ",reg);
			ngc_log("read");
			break;
	}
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
	u32 reg = ((ofB << 5) | ofA);

	//spr[reg]=rs;

	switch(reg)
	{
		case SPR_XER:
			//set_xer(rs);
			ngc_log("XER write");
			break;

		case SPR_DMAL:
			ngc_log("SPR_DMAL write");
			break;
		default:
			printf("%d spr ",reg);
			ngc_log("write");
			break;
	}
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
	//i_nimp("lwz", op);
	u32 A=ofA;
	u32 D=ofD;
	u32 d= (u32)(s32)ofSIMM16;

	if (A==0)
	{
		rmem32ub(gpr[D],d);
	}
	else
	{
		rmem32ubi(gpr[D],gpr[A],d);
	}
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

//Generated by nullGC Opcode Helper/Verifyer v 1.1.1

#undef i_nimp

#include "gc/gekko/cpu_opcode_decoder.h"