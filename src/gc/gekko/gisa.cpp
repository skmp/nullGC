//gisa tables (gisa.h) : the descriptors and the decode tree , both built by the compiler from gisa_ops.def ,
//the tree at startup w/ GISA_RT_TREE (gcc < 10) . def/use , fields and vclass at runtime
#include "gisa_cx.h"

namespace gisa
{
static_assert(cx_no_overlap(), "gisa: opcode overlap");
constexpr op_table desc_tab = cx_tab;

#if GISA_RT_TREE
dtables dt;
void init()
{
	static bool done;
	if (done)
		return;
	done = true;
	//a non constant knob , else gcc 7 tries (for minutes) to fold the call at compile time
	static volatile u32 maxbits = GISA_TREE_MAXBITS;
	static dtree_big big;
	big = build_tree(cx_tab, GOP_COUNT, maxbits, GISA_TREE_REPL);
	dt = pack_tree(big, cx_tab);
	verify(cx_self_check(dt));
}
//before main , nothing decodes earlier
static const bool dt_ready = (init(), true);
#else
constexpr dtree_big dt_big = build_tree(cx_tab, GOP_COUNT, GISA_TREE_MAXBITS, GISA_TREE_REPL);
constexpr dtables dt = pack_tree(dt_big, cx_tab);
static_assert(cx_self_check(dt), "gisa: decode tree does not round trip the op keys");
void init()
{
}
#endif

u32 fwidth(u32 kind)
{
	return ftab[kind].width;
}
u32 fclass(u32 kind)
{
	return ftab[kind].cls;
}

u32 field(u32 id, u32 kind, u32 op)
{
	const op_desc& o = desc(id);
	for (u32 i = 0; i < o.nopr; i++)
	{
		if (o.opr[i].kind != kind)
			continue;
		u32 w = ftab[kind].width;
		u32 v = (op >> o.opr[i].lo) & ((1u << w) - 1);
		if (ftab[kind].cls == C_SIMM)
			v = (u32)((s32)(v << (32 - w)) >> (32 - w));
		return v;
	}
	return 0;
}

//spr number -> state slot
static u32 spr_xs(u32 n)
{
	switch (n)
	{
	case 1:
		return XS_CA | XS_OV | XS_SO | XS_BC;
	case 8:
		return XS_LR;
	case 9:
		return XS_CTR;
	case 26:
		return XS_SRR0;
	case 27:
		return XS_SRR1;
	case 22:
	case 268:
	case 269:
	case 284:
	case 285:
		return XS_TB;
	case 920:
		return XS_HID2;
	}
	if (n >= 912 && n <= 919)
		return XS_GQR0 << (n - 912);
	return XS_SPR;
}

defuse ud(u32 id, u32 op)
{
	defuse r = {};
	if (id >= GOP_COUNT)
		return r;
	const op_desc& o = desc(id);
	u32 fl = o.flags;
	//fpr lanes : ps ops read both , singles and ps ops write both , the rest ps0
	bool rps1 = fl & F_PS;
	bool wps1 = (fl & F_PS) || o.prim == 59 || id == GOP_frspx || ((o.mem & MF_FS) && (fl & F_LOAD));
	//the register fields
	for (u32 i = 0; i < o.nopr; i++)
	{
		const operand& f = o.opr[i];
		u32 v = (op >> f.lo) & ((1u << ftab[f.kind].width) - 1);
		regset s = {};
		switch (ftab[f.kind].cls)
		{
		case C_GPR:
			s.gprs = 1u << v;
			break;
		case C_GPR0:
			s.gprs = v ? 1u << v : 0;
			break;
		case C_FPR:
			s.fps0 = s.fps1 = 1u << v;
			break;
		case C_CRF:
			s.crbits = 0xF0000000u >> (v * 4);
			break;
		case C_CRB:
			s.crbits = 0x80000000u >> v;
			break;
		case C_FSF:
		case C_FSB:
			s.xs = XS_FPSCR;
			break;
		case C_GQR:
			s.xs = XS_GQR0 << v;
			break;
		}
		if (f.role & R_RD)
		{
			r.use.gprs |= s.gprs;
			r.use.fps0 |= s.fps0;
			r.use.fps1 |= rps1 ? s.fps1 : 0;
			r.use.crbits |= s.crbits;
			r.use.xs |= s.xs;
		}
		if (f.role & R_WR)
		{
			r.def.gprs |= s.gprs;
			r.def.fps0 |= s.fps0;
			r.def.fps1 |= wps1 ? s.fps1 : 0;
			r.def.crbits |= s.crbits;
			r.def.xs |= s.xs;
		}
	}
	//implicit effects
	bool rc = (fl & F_RC) && (op & 1);
	if (rc && (fl & F_FPU))
	{
		r.def.crbits |= 0x0F000000;
		r.use.xs |= XS_FPSCR;
	}
	else if (rc || (fl & F_WCR0))
	{
		r.def.crbits |= 0xF0000000;
		r.use.xs |= XS_SO;
	}
	if ((fl & F_OE) && ((op >> 10) & 1))
	{
		r.use.xs |= XS_SO;
		r.def.xs |= XS_OV | XS_SO;
	}
	if (fl & F_WCA)
		r.def.xs |= XS_CA;
	if (fl & F_RCA)
		r.use.xs |= XS_CA;
	if ((fl & F_LKF) && (op & 1))
		r.def.xs |= XS_LR;
	if (fl & F_RSO)
		r.use.xs |= XS_SO;
	if (fl & F_FPSCR)
	{
		r.use.xs |= XS_FPSCR;
		r.def.xs |= XS_FPSCR;
	}
	//ps moves round ps0 (rn)
	if ((fl & F_PS) && !(fl & (F_FPSCR | F_LOAD | F_STORE)))
		r.use.xs |= XS_FPSCR;
	//ve/ze can keep frD
	if ((fl & F_FPSCR) && r.def.fps0)
		r.fpx0 = 1;
	//memory is one slot , a store writes part of it
	if (fl & (F_LOAD | F_STORE))
		r.use.xs |= XS_MEM;
	if (fl & F_STORE)
		r.def.xs |= XS_MEM;
	if (fl & F_BRANCH)
		r.def.xs |= XS_PC;
	//mode checks (msr[fp] [pr] , hid2[pse] [lsqe] [lce])
	if (fl & (F_FPU | F_PRIV))
		r.use.xs |= XS_MSR;
	if (fl & (F_PS | F_ILL))
		r.use.xs |= XS_HID2;
	if (o.mem & MF_RESV)
	{
		r.def.xs |= XS_RESV;
		if (fl & F_STORE)
			r.use.xs |= XS_RESV;
	}
	if (o.mem & MF_EC)
		r.use.xs |= XS_SPR;//ear
	u32 bo = (op >> 21) & 0x1F;
	u32 rt = (op >> 21) & 0x1F;
	switch (id)
	{
	case GOP_bcx:
	case GOP_bclrx:
	case GOP_bcctrx:
		if (!(bo & 4))
		{
			r.use.xs |= XS_CTR;
			r.def.xs |= XS_CTR;
		}
		if (!(bo & 16))
			r.use.crbits |= 0x80000000u >> ((op >> 16) & 0x1F);
		if (id == GOP_bclrx)
			r.use.xs |= XS_LR;
		if (id == GOP_bcctrx)
			r.use.xs |= XS_CTR;
		break;
	case GOP_mfcr:
		r.use.crbits = 0xFFFFFFFF;
		break;
	case GOP_mtcrf:
		for (u32 i = 0; i < 8; i++)
		{
			if ((op >> 12) & (0x80 >> i))
				r.def.crbits |= 0xF0000000u >> (i * 4);
		}
		break;
	case GOP_mcrxr:
		r.use.xs |= XS_CA | XS_OV | XS_SO;
		r.def.xs |= XS_CA | XS_OV | XS_SO;
		break;
	case GOP_mfmsr:
		r.use.xs |= XS_MSR;
		break;
	//msr_write : ee 0->1 , fe on w/ fpscr[fex]
	case GOP_mtmsr:
		r.use.xs |= XS_MSR | XS_FPSCR;
		r.def.xs |= XS_MSR;
		break;
	case GOP_rfi:
		r.use.xs |= XS_MSR | XS_SRR | XS_FPSCR;
		r.def.xs |= XS_MSR | XS_PC;
		break;
	case GOP_sc:
		r.use.xs |= XS_MSR;
		r.def.xs |= XS_MSR | XS_SRR | XS_PC;
		break;
	case GOP_mfspr:
	case GOP_mtspr: {
		u32 n = spr_num(op);
		u32 x = spr_xs(n);
		if (n & 0x10)
			r.use.xs |= XS_MSR;//supervisor spr
		if (id == GOP_mfspr)
			r.use.xs |= x;
		else
		{
			r.def.xs |= x;
			//shared slots , the rest of it is kept
			if (x & (XS_SPR | XS_TB))
				r.use.xs |= x;
			//locked cache dma trigger , moves memory
			if (n == 923)
				r.use.xs |= XS_MEM, r.def.xs |= XS_MEM;
		}
		break;
	}
	case GOP_mftb:
		r.use.xs |= XS_TB;
		break;
	case GOP_mfsr:
	case GOP_mfsrin:
		r.use.xs |= XS_SR;
		break;
	case GOP_mtsr:
	case GOP_mtsrin:
		r.use.xs |= XS_SR;
		r.def.xs |= XS_SR;
		break;
	case GOP_lmw:
		r.def.gprs |= 0xFFFFFFFFu << rt;
		break;
	case GOP_stmw:
		r.use.gprs |= 0xFFFFFFFFu << rt;
		break;
	//string ops , nb (0 = 32) bytes from rD up , wrapping at r31
	case GOP_lswi:
	case GOP_stswi: {
		u32 nb = (op >> 11) & 0x1F;
		u32 n = ((nb ? nb : 32) + 3) / 4;
		u32 m = 0;
		for (u32 i = 0; i < n; i++)
			m |= 1u << ((rt + i) & 31);
		if (id == GOP_lswi)
			r.def.gprs |= m;
		else
			r.use.gprs |= m;
		break;
	}
	//xer[bc] bytes , any register , may def (in use as well)
	case GOP_lswx:
		r.use.xs |= XS_BC;
		r.use.gprs = 0xFFFFFFFF;
		r.def.gprs = 0xFFFFFFFF;
		break;
	case GOP_stswx:
		r.use.xs |= XS_BC;
		r.use.gprs = 0xFFFFFFFF;
		break;
	}
	return r;
}

u32 vclass(u32 id, u32 op)
{
	if (id >= GOP_COUNT)
		return V_LOWER;
	const op_desc& o = desc(id);
	u32 v = o.vclass;
	bool rc = (o.flags & F_RC) && (op & 1);
	if (rc && (o.flags & F_FPU))
		return V_LOWER;
	if (v != V_COPY)
		return v;
	if ((o.flags & F_RSO) && ((op >> 21) & 1))
		return V_LOWER;//cmp* L=1
	if ((o.flags & F_OE) && ((op >> 10) & 1))
		return V_OVFIX;
	if (rc || (o.flags & F_WCR0))
		return V_RCFIX;
	return V_COPY;
}
}// namespace gisa
