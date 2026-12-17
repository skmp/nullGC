#pragma once
//gisa : the gekko isa , one table (gisa_ops.def) for the interpreter dispatch , the dynarec front end ,
//the disassembler and the analysers . every row is parsed by constexpr code (gisa_cx.h) into an op_desc :
//mask/key , operand fields , flags , memory access , vclass ; the decode tree is built from them the same way
//(at compile time , or at startup w/ gcc < 10 , the ps3 ppu toolchain , see GISA_RT_TREE)
//this header is the light part : ids , descriptors , decode , def/use . no constexpr parsing here
//c++17 , gcc 7 safe (no string_view literals , no consteval , no continue in constexpr loops)
#include "types.h"

namespace gisa
{
//op ids , ovh/gekko_ops.txt order (the ovh tables still check against these , tests/gisa_test.cpp)
enum gop : u16
{
#define X(n, m, p, f, mm, v) GOP_##n,
#include "gisa_ops.def"
#undef X
	GOP_COUNT,
	GOP_INVALID = GOP_COUNT
};

//operand fields , the names written in the encodings . width , class and the default role are in ftab (gisa_cx.h)
//a role suffix overrides the default : '!' written only , '+' read and written (update forms , rlwimi)
enum fkind : u8
{
	K_rD,
	K_rS,
	K_rA,
	K_rA0,//rA , 0 reads as 0 (not r0)
	K_rB,
	K_fD,
	K_fS,
	K_fA,
	K_fB,
	K_fC,
	K_crfD,
	K_crfS,
	K_crbD,
	K_crbA,
	K_crbB,
	K_fsfD,//fpscr field (mtfsfi)
	K_fsfS,//fpscr field (mcrfs)
	K_fsbD,//fpscr bit (mtfsb0/1)
	K_SIMM,
	K_UIMM,
	K_d,
	K_d12,
	K_SH,
	K_MB,
	K_ME,
	K_NB,
	K_TO,
	K_BO,
	K_BI,//read only if bo[4]=0 , see ud()
	K_BD,//word displacement , sign extended
	K_LI,//word displacement , sign extended
	K_Rc,
	K_OE,
	K_LK,
	K_AA,
	K_w,
	K_i,//gqr number (psq)
	K_L,
	K_CRM,
	K_FM,
	K_SR,
	K_IMM,
	K_spr,//split field , spr_num() puts the halves back
	K_tbr,
	K_COUNT
};
//field classes
enum fcls : u8
{
	C_NONE,
	C_GPR,
	C_GPR0,
	C_FPR,
	C_CRF,
	C_CRB,
	C_FSF,
	C_FSB,
	C_IMM,
	C_SIMM,
	C_BIT,
	C_SPR,
	C_SR,
	C_GQR
};
//roles
enum : u8
{
	R_RD = 1,
	R_WR = 2
};

//op flags (column 4) , what the encoding can't say
enum : u32
{
	F_LOAD = 1 << 0,//reads memory
	F_STORE = 1 << 1,//writes memory
	F_CACHE = 1 << 2,//cache/tlb management
	F_FPU = 1 << 3,//fp_check (msr[fp]) , Rc writes cr1
	F_PS = 1 << 4,//ps_check/psq_check (hid2[pse] , [lsqe])
	F_WCA = 1 << 5,//writes xer[ca]
	F_RCA = 1 << 6,//reads xer[ca]
	F_WCR0 = 1 << 7,//always writes cr0 (andi. andis. addic. stwcx.)
	F_PRIV = 1 << 8,//supervisor only
	F_ENDBLK = 1 << 9,//ends a guest block (events are delivered after it , see ends_block())
	F_BRANCH = 1 << 10,
	F_TRAP = 1 << 11,//tw twi sc
	F_SYNC = 1 << 12,//ordering only
	F_FPSCR = 1 << 13,//reads rn/enables , writes status bits
	F_RSO = 1 << 14,//copies xer[so] into a cr field (cmp*)
	F_SPR = 1 << 15,//effects depend on the spr number (mfspr mtspr)
	F_TIME = 1 << 16,//reads the time base / dec (time_obs() adds mfspr/mtspr of dec/tb)
	F_ILL = 1 << 17,//illegal in some modes (dcbz_l w/ hid2[lce]=0)
	//set by the parser
	F_RC = 1 << 24,//has Rc , cr0 (int) / cr1 (fp) when set
	F_OE = 1 << 25,//has OE , xer[ov] [so] when set
	F_LKF = 1 << 26,//has LK , lr when set
};

//memory access (column 5) , MEM(size , MF_*) . size 0 : from the gqr (psq)
#define MEM(sz, f) ((u32)(sz) | (u32)(f))
enum : u32
{
	MF_SIZE = 0x3F,
	MF_SX = 1 << 6,//sign extended
	MF_BR = 1 << 7,//byte reversed
	MF_FS = 1 << 8,//f32 in memory , f64 in the fpr (lfs/stfs conversions)
	MF_FIW = 1 << 9,//stfiwx , low word of the fpr bits
	MF_PSQ = 1 << 10,//quantized , type/scale from gqr[i]
	MF_MULTI = 1 << 11,//lmw/stmw , words rD..r31
	MF_STR = 1 << 12,//string , bytes from NB / xer[bc]
	MF_RESV = 1 << 13,//lwarx/stwcx. reservation
	MF_CL = 1 << 14,//whole 32 byte line (dcbz , dcbz_l)
	MF_EC = 1 << 15,//external control (eciwx/ecowx , ear)
	//set by the parser
	MF_UPD = 1 << 16,//update form , rA <- ea
	MF_X = 1 << 17,//indexed , ea = rA0 + rB
};

//ps3 virtualizer class (column 6) , provisional , audited against cpu_ops_*.cpp in P7 (design 19)
//vclass() refines V_COPY by Rc/OE
enum vcls : u8
{
	V_LOWER,
	V_COPY,
	V_RCFIX,
	V_OVFIX,
	V_CAFIX,
	V_FPFIX,
	V_MEM
};

//exceptions an op may raise (derived) , the exact condition is the handler's
enum : u8
{
	TR_FPU = 1 << 0,//fp unavailable
	TR_PRIV = 1 << 1,//privileged in user mode
	TR_PROG = 1 << 2,//trap , sc , illegal (ps w/o pse , bad spr , dcbz_l)
	TR_FPE = 1 << 3,//fp enabled exception (fe0|fe1 w/ an enabled exception)
	TR_ALIGN = 1 << 4,//alignment (lmw stmw lwarx stwcx. eciwx ecowx dcbz , fp loads / stores)
	TR_DSI = 1 << 5,//dsi (eciwx/ecowx w/ ear[e]=0)
	TR_SC = 1 << 6,//system call
};

struct operand
{
	u8 kind;//fkind
	u8 lo;//lsb in the word
	u8 role;//R_RD|R_WR
};

struct op_desc
{
	const char* name;
	u32 mask, key;
	u32 flags;//F_*
	u32 mem;//MEM()
	u8 vclass;
	u8 trap;//TR_*
	u8 prim;
	u8 nopr;
	operand opr[8];
	u64 kinds;//bit per fkind present
};

//the descriptors , [GOP_INVALID] is a mask 0 key 1 entry that never matches
struct op_table
{
	op_desc o[GOP_COUNT + 1];
};
extern const op_table desc_tab;
static INLINE const op_desc& desc(u32 id)
{
	return desc_tab.o[id];
}

//decode tree : an entry is an op id (|CHK when the word still has to match its mask/key) , or NODE|n , node n
//indexes lut[base + ((op >> shift) & msk)] , msk = (1<<bits)-1 . the root is the primary opcode , every other node
//hangs off it (pack_tree checks) . l1[] is the root w/ the nodes unpacked : e is the leaf , or NODE|base
//drk's 2006 ohv split (longest run every candidate fixes) , widened over bits most fix (replication)
#define GISA_NODE 0x8000
#define GISA_CHK 0x4000
#define GISA_MAXL 4608
#define GISA_MAXN 64
struct dnode
{
	u8 shift, bits;
	u16 base;
	u32 msk;
};
static_assert(GISA_MAXL <= GISA_NODE, "a lut index fits next to the NODE bit");
struct dl1
{
	u32 msk;
	u16 e;
	u8 shift, rsvd;
};
struct dmk
{
	u32 mask, key;
};
//the hot parts first (small offsets on a32/ppc)
struct dtables
{
	dl1 l1[64];
	dmk mk[GOP_COUNT + 1];
	u16 lut[GISA_MAXL];
	u16 root;
	u32 nlut, nnode;
	dnode node[GISA_MAXN];
	u8 endb[GOP_COUNT + 1];//1 F_ENDBLK , 2 mtspr (depends on the spr)
};
//built by the compiler , or at startup (GISA_RT_TREE , gcc < 10 : the constexpr tree costs 20-30s a TU on gcc 7.5)
#ifndef GISA_RT_TREE
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 10
#define GISA_RT_TREE 1
#else
#define GISA_RT_TREE 0
#endif
#endif
#if GISA_RT_TREE
extern dtables dt;
#else
extern const dtables dt;
#endif

//op id of a word , GOP_INVALID if nothing matches
static INLINE u32 decode(u32 op)
{
	const dl1& r = dt.l1[op >> 26];
	u32 e = r.e;
	if (e & GISA_NODE)
		e = dt.lut[(e & ~GISA_NODE) + ((op >> r.shift) & r.msk)];
	if (e & GISA_CHK)
	{
		e &= ~GISA_CHK;
		if ((op & dt.mk[e].mask) != dt.mk[e].key)
			e = GOP_INVALID;
	}
	return e;
}

//---- fields ----
u32 fwidth(u32 kind);
u32 fclass(u32 kind);
//field value , sign extended for SIMM d d12 BD LI , 0 if the op has no such field (has() tells)
u32 field(u32 id, u32 kind, u32 op);
static INLINE bool has(u32 id, u32 kind)
{
	return (desc(id).kinds >> kind) & 1;
}
//spr/tbr number from the split field
static INLINE u32 spr_num(u32 op)
{
	return ((op >> 16) & 0x1F) | (((op >> 11) & 0x1F) << 5);
}

//---- def/use for this word ----
//def is a must def : a slot the op writes only in part (or only sometimes) is in use too , so liveness
//(live_in = use | (live_out & ~def)) and dce can take def as a kill . the shared slots (XS_SPR , XS_TB , XS_SR ,
//XS_MEM) are always partial , lswx lists every gpr in both (xer[bc] picks them) . fprs are two lanes , fps0/fps1 :
//double ops , moves and lfd* write ps0 and keep ps1 , singles (frsp , fres , lfs*) and ps ops write both
//one mode dependent case : w/ fpscr[ve] / [ze] set an invalid op / zero divide leaves frD alone . defuse.fpx0 marks
//those ops , their fpr defs hold only under MT_FPX0 (enables clear , what the dynarec compiles fp code for)
//xs bits : the scalar state slots
enum : u32
{
	XS_CA = 1 << 0,
	XS_OV = 1 << 1,
	XS_SO = 1 << 2,
	XS_BC = 1 << 3,//xer byte count
	XS_LR = 1 << 4,
	XS_CTR = 1 << 5,
	XS_FPSCR = 1 << 6,
	XS_MSR = 1 << 7,
	XS_SRR0 = 1 << 8,
	XS_HID2 = 1 << 9,
	XS_SPR = 1 << 10,//any other spr (sprg , bats , hid0 , wpar , dma , pmc , ..) , one slot
	XS_TB = 1 << 11,//time base / dec , one slot
	XS_SR = 1 << 12,//segment registers , one slot
	XS_RESV = 1 << 13,//lwarx reservation
	XS_MEM = 1 << 14,
	XS_PC = 1 << 15,//control flow (branches , rfi , sc)
	XS_GQR0 = 1 << 16,//8 bits , gqr0..7
	XS_SRR1 = 1 << 24,
	XS_SRR = XS_SRR0 | XS_SRR1
};
//(member names stay clear of the interpreter's register macros : gpr fpr cr rd ..)
struct regset
{
	u32 gprs;
	u32 fps0, fps1;//fpr lanes
	u32 crbits;//bit 31-n is cr bit n (ppc order , like mfcr)
	u32 xs;//XS_*
};
struct defuse
{
	regset use, def;
	u32 fpx0;//1 : the fpr defs need fpscr[ve] [ze] clear , else frD may be kept
};
defuse ud(u32 id, u32 op);

//---- block structure / timing ----
//mtspr numbers that end a block (hid0 [icfi flush] , hid2 , gqr , wpar , dmal , dec , tbl/tbu : mode , time , code)
static INLINE bool mtspr_ends(u32 n)
{
	return n == 1008 || n == 920 || (n >= 912 && n <= 919) || n == 921 || n == 923 || n == 22 || n == 284 || n == 285;
}
//guest blocks end after this op , events/interrupts are delivered only there (or after BLK_CAP ops , or an exception)
//this is the rule (no list elsewhere is normative) : the dynarec front end asks it , the interpreter's handler
//table wraps the ops it is true for (cpu_ops.cpp)
static INLINE bool ends_block(u32 id, u32 op)
{
	u32 b = dt.endb[id];
	return b && (b == 1 || mtspr_ends(spr_num(op)));
}
//longest guest block w/o a block ending op , the interpreter and the dynarec count the same
#define GISA_BLK_CAP 64
//reads or writes the time base / dec
static INLINE bool time_obs(u32 id, u32 op)
{
	if (desc(id).flags & F_TIME)
		return true;
	if (id != GOP_mfspr && id != GOP_mtspr)
		return false;
	u32 n = spr_num(op);
	return n == 22 || n == 268 || n == 269 || n == 284 || n == 285;
}
//vclass for this word : V_COPY w/ Rc -> V_RCFIX , w/ OE -> V_OVFIX , cmp* w/ L=1 -> V_LOWER
u32 vclass(u32 id, u32 op);

//startup (GISA_RT_TREE) , no-op otherwise
void init();
}// namespace gisa
