//x64 peephole , layout , emit (x64.h) . owner : x64 module
//layout : the region's blocks in index order (block 0 the entry) , exit blocks (BF_EXIT : side exits) after them as
//the cold part ; a branch to the next block is dropped , jcc t , f w/ f next is one jcc . rel8 / rel32 : every node's
//size is known before (a dry run of its emitter , the rt sites at a bound) , a forward branch is short when the
//bytes up to its target fit rel8 even w/ every branch long ; if a site was bigger than the bound the block is
//emitted again w/ long branches only
#include "x64.h"
#include "x64_enc.h"
#include "rt.h"

//---- peephole (after ra) ----
//h_copy d <- a right before a two address add / shl (1..3) whose a0 is that copy : lea d , [a + b] (the flags of
//the add unread) . marks the copy NF_FUSED , the emitter writes the pair as one lea
static bool flags_read_after(const nfn& f, u32 i, u32 lim)
{
	for (u32 k = i; k < lim; k++)
	{
		const irn& n = f.n[f.seq[k]];
		if (!is_hop(n.op))
			return true;
		u32 hf = hopi(n.op).hf;
		if (hf & HF_RF)
			return true;
		if (hf & (HF_WF | HF_CALL))
			return false;
		if (kOps[n.op].fl & OF_TERM)
			return false;
	}
	return false;
}
static bool lea_pair(const nfn& f, u32 cid, u32 nid)
{
	const irn& c = f.n[cid];
	const irn& n = f.n[nid];
	if (c.op != OP_h_copy || okind(c.a[0]) != K_VAL || f.hreg[cid][0] == HR_NONE)
		return false;
	if (hr_cls(f.hreg[cid][0]) != X64C_G || (n.ty != T_I32 && n.ty != T_I64))
		return false;
	if (okind(n.a[0]) != K_VAL || val_id(n.a[0]) != cid || val_res(n.a[0]))
		return false;
	//add c , c (ra gave both operands the copy) : the lea would read d before the copy wrote it
	if (n.op == OP_x64_add)
		return (okind(n.a[1]) == K_VAL && val_id(n.a[1]) != cid) || okind(n.a[1]) == K_IMM;
	if (n.op == OP_x64_shl)
		return okind(n.a[1]) == K_IMM && imm_val(n.a[1]) >= 1 && imm_val(n.a[1]) <= 3;
	return false;
}
static void peep_run(nfn& f, const jit_profile& p)
{
	for (u32 b = 0; b < f.nb; b++)
		for (u32 i = blk_beg(f, b); i + 1 < blk_lim(f, b); i++)
		{
			u32 id = f.seq[i];
			f.n[id].fl &= ~NF_FUSED;
			if (lea_pair(f, id, f.seq[i + 1]) && !flags_read_after(f, i + 2, blk_lim(f, b)))
			{
				f.n[id].fl |= NF_FUSED;
				x64_st.peep++;
				i++;
			}
		}
}
const jit_pass P_x64_peep = { "x64_peep", peep_run, P_HIR | P_RA, 0, 0 };

//---- emit ----
//a site the runtime emits , its size bound for the layout
#define SITE_MAX 64
#define EMAXFIX 1024
struct ectx
{
	nfn* f;
	rt_bld* b;
	cbuf* c;
	bool dry;//sizing run : no sites , branches long
	bool longonly;
	u16 order[NIR_MAXB], pos[NIR_MAXB];//layout , block -> its index in it
	u32 boff[NIR_MAXB];//block offsets (this run) , est[] : upper bounds (sizing run)
	u32 est[NIR_MAXB + 1];
	u32 nsz[NIR_MAXN];//node sizes , sizing run
	u8 bound[NIR_MAXB];//block emitted (its offset known)
	struct
	{
		u32 at;
		u16 blk;
		u8 rel8;
	} fix[EMAXFIX];
	u32 nfix;
	u32 cur;//current block
	u32 dnode;//the current node's offset in the sizing run (an upper bound of where it lands)
	bool bad;
};

static INLINE u32 hreg_of(const nfn& f, opnd o)
{
	return hr_reg(f.hreg[val_id(o)][val_res(o)]);
}
static INLINE u32 dreg(const nfn& f, u32 id, u32 r = 0)
{
	return hr_reg(f.hreg[id][r]);
}
static INLINE bool is_kop(opnd o)
{
	return okind(o) == K_IMM || okind(o) == K_POOL;
}
static INLINE u64 kv(const nfn& f, opnd o)
{
	return okind(o) == K_POOL ? f.pool[pool_idx(o)] : (u64)(s64)imm_val(o);
}
static INLINE u32 wid(u32 ty)
{
	return ty == T_I64 || ty == T_PTR ? 64 : 32;
}
static INLINE xm ctx_m(s32 ofs)
{
	return xm_b(X64_BASE, ofs);
}
static xm slot_m(u32 s)
{
	if (s >= S_SYN0)
		return xm_b(X_RSP, RT_SYN_OFS + 8 * (s32)(s - S_SYN0));
	return ctx_m(slot_inf(s).ofs);
}
static INLINE xm spill_m(u32 k)
{
	return xm_b(X_RSP, RT_SPILL_OFS + 8 * (s32)k);
}

static void e_fail(ectx& E, const char* what, u32 id)
{
	if (!E.bad && !E.dry)
		nir_fail(*E.f, "x64_emit: %s (%s)", what, op_name(E.f->n[id].op));
	E.bad = true;
}

//a branch to block t (a jcc w/ cc , or jmp : cc 0xFF)
static void e_branch(ectx& E, u32 cc, u32 t, u32 here)
{
	cbuf& c = *E.c;
	if (E.bound[t])
	{
		u64 tgt = c.at + E.boff[t];
		if (cc == 0xFF)
		{
			s64 d8 = (s64)(tgt - (cb_pc(c) + 2));
			if (!E.dry && !E.longonly && d8 >= -128 && d8 <= 127)
			{
				u32 at = x_jmp8(c);
				cb_rel8(c, at, tgt);
			}
			else if (!x_jmp(c, tgt))
				E.bad = true;
		}
		else if (!E.dry && !E.longonly)
			x_jcc(c, cc, tgt);
		else
		{
			u32 at = x_jcc32(c, cc);
			cb_rel32(c, at, tgt);
		}
		return;
	}
	//forward : short if the target's offset in the sizing run (every branch long , sites at their bound) is in
	//reach from this node's offset there ; nothing in between got bigger since
	bool s8 = !E.dry && !E.longonly && E.est[E.pos[t]] - E.dnode <= 127;
	u32 at = s8 ? (cc == 0xFF ? x_jmp8(c) : x_jcc8(c, cc)) : (cc == 0xFF ? x_jmp32(c) : x_jcc32(c, cc));
	if (E.nfix >= EMAXFIX)
	{
		E.bad = true;
		return;
	}
	E.fix[E.nfix].at = at;
	E.fix[E.nfix].blk = (u16)t;
	E.fix[E.nfix].rel8 = s8;
	E.nfix++;
}

//mov d , imm / reg value of width w
static void e_movk(cbuf& c, u32 w, u32 d, u64 v)
{
	x_mov_ri(c, w, d, w == 64 ? v : (u32)v);
}

//a two address alu row
static void e_alu(ectx& E, u32 id, u32 aop)
{
	const nfn& f = *E.f;
	const irn& n = f.n[id];
	u32 w = wid(n.ty), d = dreg(f, id);
	if (is_kop(n.a[1]))
		x_alu_ri(*E.c, aop, w, d, (s32)kv(f, n.a[1]));
	else
		x_alu(*E.c, aop, w, d, hreg_of(f, n.a[1]));
}
static void e_shift(ectx& E, u32 id, u32 sop)
{
	const nfn& f = *E.f;
	const irn& n = f.n[id];
	u32 w = wid(n.ty), d = dreg(f, id);
	if (is_kop(n.a[1]))
		x_shift_i(*E.c, sop, w, d, (u32)kv(f, n.a[1]));
	else
		x_shift(*E.c, sop, w, d);
}

//the generic rows
static void e_ldctx(ectx& E, u32 id)
{
	const nfn& f = *E.f;
	const irn& n = f.n[id];
	u32 s = slot_of(n.a[0]), d = dreg(f, id);
	cbuf& c = *E.c;
	if (hr_cls(f.hreg[id][0]) == X64C_X)
	{
		x_movsd_ld(c, d, slot_m(s));
		return;
	}
	if (s >= S_SYN0)
	{
		x_ld(c, wid(n.ty), d, slot_m(s));
		return;
	}
	slot_info si = slot_inf(s);
	if (si.ty == T_I1 || si.ty == T_I8)
		x_ld8zx(c, d, slot_m(s));
	else
		x_ld(c, 32, d, slot_m(s));
}
static void e_stctx(ectx& E, u32 id)
{
	const nfn& f = *E.f;
	const irn& n = f.n[id];
	u32 s = slot_of(n.a[0]);
	opnd v = n.a[1];
	cbuf& c = *E.c;
	xm m = slot_m(s);
	u32 w = s >= S_SYN0 ? wid(n.ty) : 32;
	bool byte = s < S_SYN0 && (slot_inf(s).ty == T_I1 || slot_inf(s).ty == T_I8);
	if (is_kop(v))
	{
		u64 k = kv(f, v);
		if (byte)
			x_st8_i(c, m, (u32)k);
		else if (w == 64 && (s64)k != (s64)(s32)k)
			e_fail(E, "a 64 bit constant store", id);
		else
			x_st_i(c, w, m, (s32)k);
		return;
	}
	u32 r = hreg_of(f, v);
	if (hr_cls(f.hreg[val_id(v)][val_res(v)]) == X64C_X)
		x_movsd_st(c, m, r);
	else if (byte)
		x_st8(c, m, r);
	else
		x_st(c, w, m, r);
}

static bool e_node(ectx& E, u32 id, u32 i, u32 lim);

//the block's nodes
static void e_block(ectx& E, u32 b)
{
	nfn& f = *E.f;
	u32 dp = E.est[E.pos[b]];
	for (u32 i = blk_beg(f, b); i < blk_lim(f, b) && !E.bad; i++)
	{
		u32 id = f.seq[i];
		u32 l0 = E.c->len;
		E.dnode = dp;
		dp += E.nsz[id];
		if (!e_node(E, id, i, blk_lim(f, b)))
		{
			//fused w/ the next node : both are in this one
			if (E.dry)
				E.nsz[id] = E.c->len - l0;
			i++;
			continue;
		}
		if (E.dry)
			E.nsz[id] = E.c->len - l0;
	}
}

//false : the node took the next one too (a fused pair)
static bool e_node(ectx& E, u32 id, u32 i, u32 lim)
{
	nfn& f = *E.f;
	const irn& n = f.n[id];
	cbuf& c = *E.c;
	rt_bld& b = *E.b;
	const op_info& o = kOps[n.op];
	//rows w/o side effects nobody reads (ra gave the results no register) . select never leaves a flags reader
	//behind such a row (a carry out keeps its sum alive)
	if (o.nr && !(o.fl & (OF_SIDE | OF_CALL | OF_TERM)) && f.hreg[id][0] == HR_NONE && (o.nr < 2 || f.hreg[id][1] == HR_NONE))
		return true;
	u32 w = wid(n.ty);
	switch (n.op)
	{
	//---- generic ----
	case OP_h_copy: {
		u32 d = dreg(f, id);
		if (okind(n.a[0]) == K_HREG)
		{
			u32 s = hr_reg(opay(n.a[0]));
			if (s != d)
				x_mov(c, 64, d, s);
			return true;
		}
		u32 s = hreg_of(f, n.a[0]);
		if (n.fl & NF_FUSED)
		{
			//lea d , [s + b] / [s << k]
			u32 nid = f.seq[i + 1];
			const irn& nx = f.n[nid];
			u32 nw = wid(nx.ty);
			if (nx.op == OP_x64_add && okind(nx.a[1]) == K_IMM)
				x_lea(c, nw, d, xm_b(s, imm_val(nx.a[1])));
			else if (nx.op == OP_x64_add)
				x_lea(c, nw, d, xm_bi(s, hreg_of(f, nx.a[1]), 0, 0));
			else
				x_lea(c, nw, d, xm_bi(XR_NONE, s, (u32)imm_val(nx.a[1]), 0));
			return false;
		}
		if (s == d)
			return true;
		if (hr_cls(f.hreg[id][0]) == X64C_X)
			x_movaps(c, d, s);
		else
			x_mov(c, w == 64 ? 64 : 32, d, s);
		return true;
	}
	case OP_h_const: {
		u32 d = dreg(f, id);
		if (hr_cls(f.hreg[id][0]) == X64C_X)
		{
			e_fail(E, "an xmm constant", id);
			return true;
		}
		u64 v = okind(n.a[0]) == K_POOL ? f.pool[pool_idx(n.a[0])] : f.aux[id];
		e_movk(c, w, d, v);
		return true;
	}
	case OP_h_fill:
		if (hr_cls(f.hreg[id][0]) == X64C_X)
			x_movsd_ld(c, dreg(f, id), spill_m((u32)kv(f, n.a[0])));
		else
			x_ld(c, 64, dreg(f, id), spill_m((u32)kv(f, n.a[0])));
		return true;
	case OP_h_spill: {
		opnd v = n.a[1];
		u32 r = hreg_of(f, v);
		if (hr_cls(f.hreg[val_id(v)][val_res(v)]) == X64C_X)
			x_movsd_st(c, spill_m((u32)kv(f, n.a[0])), r);
		else
			x_st(c, 64, spill_m((u32)kv(f, n.a[0])), r);
		return true;
	}
	case OP_h_ldctx:
		e_ldctx(E, id);
		return true;
	case OP_h_stctx:
		e_stctx(E, id);
		return true;
	case OP_h_gblk:
		if (E.dry)
			c.len += SITE_MAX;
		else
			rt_x64_gblk(b, f.aux[id], jit_blen(f, f.gidx[id]), f.smap ? f.smap[id] : NIR_NOSMAP);
		return true;
	case OP_h_interp:
		if (E.dry)
			c.len += SITE_MAX;
		else
			rt_x64_interp(b, f.gidx[id], jit_rem_at(f, id));
		return true;
	case OP_h_br: {
		u32 t = blk_id(n.a[0]);
		if (E.pos[E.cur] + 1 < f.nb && E.order[E.pos[E.cur] + 1] == t)
			return true;
		e_branch(E, 0xFF, t, E.cur);
		return true;
	}
	case OP_h_exit:
	case OP_h_exit_npc:
	case OP_h_exit_ind: {
		u32 k = (u32)kv(f, n.a[n.op == OP_h_exit_ind ? 1 : 0]);
		u32 rem = jit_rem_after(f, id);
		if (E.dry)
			c.len += SITE_MAX;
		else if (n.op == OP_h_exit)
			rt_x64_exit(b, k, f.aux[id], rem);
		else if (n.op == OP_h_exit_npc)
			rt_x64_exit_npc(b, k, rem);
		else
			rt_x64_exit_ind(b, k, hreg_of(f, n.a[0]), rem);
		return true;
	}
	//---- x64 ----
	case OP_x64_add:
		e_alu(E, id, XA_ADD);
		return true;
	case OP_x64_sub:
		e_alu(E, id, XA_SUB);
		return true;
	case OP_x64_and:
		e_alu(E, id, XA_AND);
		return true;
	case OP_x64_or:
		e_alu(E, id, XA_OR);
		return true;
	case OP_x64_xor:
		e_alu(E, id, XA_XOR);
		return true;
	case OP_x64_adc:
		e_alu(E, id, XA_ADC);
		return true;
	case OP_x64_neg:
		x_neg(c, w, dreg(f, id));
		return true;
	case OP_x64_not:
		x_not(c, w, dreg(f, id));
		return true;
	case OP_x64_imul: {
		u32 d = dreg(f, id);
		if (is_kop(n.a[1]))
			x_imul_ri(c, w, d, d, (s32)kv(f, n.a[1]));
		else
			x_imul(c, w, d, hreg_of(f, n.a[1]));
		return true;
	}
	case OP_x64_shl:
		e_shift(E, id, XS_SHL);
		return true;
	case OP_x64_shr:
		e_shift(E, id, XS_SHR);
		return true;
	case OP_x64_sar:
		e_shift(E, id, XS_SAR);
		return true;
	case OP_x64_rol:
		e_shift(E, id, XS_ROL);
		return true;
	case OP_x64_slw:
	case OP_x64_srw:
	case OP_x64_sraw: {
		//the 64 bit shift of the zero (sign) extended value by cl (6 bits) , then the low word
		u32 d = dreg(f, id);
		if (is_kop(n.a[1]))
		{
			e_fail(E, "an imm count", id);
			return true;
		}
		if (n.op == OP_x64_sraw)
			x_movsxd(c, d, d);
		x_shift(c, n.op == OP_x64_slw ? XS_SHL : n.op == OP_x64_srw ? XS_SHR
		                                                            : XS_SAR,
		        64, d);
		if (n.op != OP_x64_srw)
			x_mov(c, 32, d, d);
		return true;
	}
	case OP_x64_imulo: {
		//d = a * b , of -> 0 / 1 . d may be a's or b's register (a dying operand)
		u32 d = dreg(f, id), a = hreg_of(f, n.a[0]);
		if (is_kop(n.a[1]))
			x_imul_ri(c, 32, d, a, (s32)kv(f, n.a[1]));
		else
		{
			u32 bb = hreg_of(f, n.a[1]);
			if (d == bb)
			{
				bb = a;
				a = d;
			}
			if (d != a)
				x_mov(c, 32, d, a);
			x_imul(c, 32, d, bb);
		}
		x_setcc(c, XC_O, d);
		x_movzx8(c, d, d);
		return true;
	}
	case OP_x64_mulhs:
	case OP_x64_mulhu:
		x_grp3(c, n.op == OP_x64_mulhs ? XG_IMUL : XG_MUL, 32, hreg_of(f, n.a[1]));
		return true;
	case OP_x64_divs: {
		//eax / ecx , x/0 and 0x80000000/-1 : eax >> 31
		u32 y = hreg_of(f, n.a[1]);
		x_test(c, 32, y, y);
		u32 z = x_jcc8(c, XC_E);
		x_alu_ri(c, XA_CMP, 32, y, -1);
		u32 ok = x_jcc8(c, XC_NE);
		x_alu_ri(c, XA_CMP, 32, X_RAX, (s32)0x80000000);
		u32 ov = x_jcc8(c, XC_E);
		cb_rel8(c, ok, cb_pc(c));
		x_cdq(c);
		x_grp3(c, XG_IDIV, 32, y);
		u32 done = x_jmp8(c);
		cb_rel8(c, z, cb_pc(c));
		cb_rel8(c, ov, cb_pc(c));
		x_shift_i(c, XS_SAR, 32, X_RAX, 31);
		cb_rel8(c, done, cb_pc(c));
		return true;
	}
	case OP_x64_divu: {
		//x/0 : 0
		u32 y = hreg_of(f, n.a[1]);
		x_test(c, 32, y, y);
		u32 z = x_jcc8(c, XC_E);
		x_alu(c, XA_XOR, 32, X_RDX, X_RDX);
		x_grp3(c, XG_DIV, 32, y);
		u32 done = x_jmp8(c);
		cb_rel8(c, z, cb_pc(c));
		x_alu(c, XA_XOR, 32, X_RAX, X_RAX);
		cb_rel8(c, done, cb_pc(c));
		return true;
	}
	case OP_x64_clz: {
		//bsr ; 0 -> 63 ; ^ 31
		u32 d = dreg(f, id);
		x_bsr(c, 32, d, hreg_of(f, n.a[0]));
		u32 nz = x_jcc8(c, XC_NE);
		x_mov_ri(c, 32, d, 63);
		cb_rel8(c, nz, cb_pc(c));
		x_alu_ri(c, XA_XOR, 32, d, 31);
		return true;
	}
	case OP_x64_sx8:
		x_movsx8(c, dreg(f, id), hreg_of(f, n.a[0]));
		return true;
	case OP_x64_sx16:
		x_movsx16(c, dreg(f, id), hreg_of(f, n.a[0]));
		return true;
	case OP_x64_lea: {
		s32 disp = (s32)f.aux[id] >> 2;
		u32 sc = f.aux[id] & 3;
		u32 bs = hreg_of(f, n.a[0]);
		if (n.a[1])
			x_lea(c, w, dreg(f, id), xm_bi(bs, hreg_of(f, n.a[1]), sc, disp));
		else
			x_lea(c, w, dreg(f, id), xm_b(bs, disp));
		return true;
	}
	case OP_x64_crpack: {
		u32 d = dreg(f, id);
		x_imul_ri(c, 32, d, hreg_of(f, n.a[0]), 0x08040201);
		x_shift_i(c, XS_SHR, 32, d, 24);
		return true;
	}
	case OP_x64_crunpk: {
		u32 d = dreg(f, id);
		x_imul_ri(c, 32, d, hreg_of(f, n.a[0]), 0x08040201);
		x_shift_i(c, XS_SHR, 32, d, 3);
		x_alu_ri(c, XA_AND, 32, d, 0x01010101);
		return true;
	}
	case OP_x64_cmp:
		if (is_kop(n.a[1]))
			x_alu_ri(c, XA_CMP, w, hreg_of(f, n.a[0]), (s32)kv(f, n.a[1]));
		else
			x_alu(c, XA_CMP, w, hreg_of(f, n.a[0]), hreg_of(f, n.a[1]));
		return true;
	case OP_x64_test:
		if (is_kop(n.a[1]))
			x_test_ri(c, w, hreg_of(f, n.a[0]), (u32)kv(f, n.a[1]));
		else
			x_test(c, w, hreg_of(f, n.a[0]), hreg_of(f, n.a[1]));
		return true;
	case OP_x64_bt:
		x_bt_i(c, 32, hreg_of(f, n.a[0]), (u32)kv(f, n.a[1]));
		return true;
	case OP_x64_setcc: {
		u32 d = dreg(f, id);
		x_setcc(c, (u32)kv(f, n.a[0]), d);
		x_movzx8(c, d, d);
		return true;
	}
	case OP_x64_cmov:
		x_cmov(c, (u32)kv(f, n.a[0]), w, dreg(f, id), hreg_of(f, n.a[1]));
		return true;
	case OP_x64_ldm:
		x_ld(c, 32, dreg(f, id), ctx_m((s32)f.aux[id]));
		return true;
	case OP_x64_stm:
		if (is_kop(n.a[0]))
			x_st_i(c, 32, ctx_m((s32)f.aux[id]), (s32)kv(f, n.a[0]));
		else
			x_st(c, 32, ctx_m((s32)f.aux[id]), hreg_of(f, n.a[0]));
		return true;
	case OP_x64_setm:
		x_setcc_m(c, (u32)kv(f, n.a[0]), ctx_m((s32)f.aux[id]));
		return true;
	case OP_x64_stb:
		if (is_kop(n.a[0]))
			x_st8_i(c, ctx_m((s32)f.aux[id]), (u32)kv(f, n.a[0]));
		else
			x_st8(c, ctx_m((s32)f.aux[id]), hreg_of(f, n.a[0]));
		return true;
	case OP_x64_jcc: {
		u32 cc = (u32)kv(f, n.a[0]), t = blk_id(n.a[1]), e = blk_id(n.a[2]);
		u32 nx = E.pos[E.cur] + 1 < f.nb ? E.order[E.pos[E.cur] + 1] : NIR_NOBLK;
		if (e == nx)
			e_branch(E, cc, t, E.cur);
		else if (t == nx)
			e_branch(E, cc ^ 1, e, E.cur);
		else
		{
			e_branch(E, cc, t, E.cur);
			e_branch(E, 0xFF, e, E.cur);
		}
		return true;
	}
	case OP_x64_evcall:
	case OP_x64_evcallv: {
		//imm arguments into their registers (the others are there , ra) , then the call site
		static const u8 areg[3] = { X64_ARG0, X64_ARG1, X64_ARG2 };
		u64 pw = f.pool[f.aux[id]];
		u32 mop = (u32)(pw >> 32);
		const op_info& mo = kOps[mop];
		for (u32 k = 0; k < 3; k++)
			if (is_kop(n.a[k]))
			{
				u32 at = k < mo.na ? (mo.at[k] == T_ANY ? n.ty : mo.at[k]) : (u32)T_I32;
				u32 aw = wid(at);
				u64 v = kv(f, n.a[k]);
				if (aw == 32)
					v &= at == T_I1 ? 1 : at == T_I8      ? 0xFF
					                      : at == T_I16   ? 0xFFFF
					                        : at == T_CR4 ? 0xF
					                                      : 0xFFFFFFFF;
				e_movk(c, aw, areg[k], v);
			}
		if (E.dry)
			c.len += SITE_MAX;
		else
			rt_x64_evcall(b, mop, (u32)pw, n.op == OP_x64_evcall ? (u32)n.ty : (u32)T_NONE, f.gidx[id], jit_rem_at(f, id));
		return true;
	}
	}
	e_fail(E, "no emitter", id);
	return true;
}

static bool e_run(ectx& E)
{
	nfn& f = *E.f;
	cbuf& c = *E.c;
	u32 base = c.len;
	E.nfix = 0;
	E.bad = false;
	memset(E.bound, 0, sizeof(E.bound));
	for (u32 k = 0; k < f.nb && !E.bad; k++)
	{
		u32 b = E.order[k];
		E.cur = b;
		E.boff[b] = c.len - base;
		E.bound[b] = 1;
		if (E.dry)
			E.est[k] = c.len - base;
		//forward branches aimed here
		for (u32 x = 0; x < E.nfix; x++)
			if (E.fix[x].blk == b)
			{
				bool ok = E.fix[x].rel8 ? cb_rel8(c, E.fix[x].at, cb_pc(c)) : cb_rel32(c, E.fix[x].at, cb_pc(c));
				if (!ok)
					E.bad = true;
				E.fix[x] = E.fix[--E.nfix];
				x--;
			}
		e_block(E, b);
	}
	if (E.dry)
		E.est[f.nb] = c.len - base;
	return !E.bad && !E.nfix;
}

static ectx ex;

bool x64_emit(nfn& f, rt_bld& b)
{
	ectx& E = ex;
	E.f = &f;
	E.b = &b;
	if (!(f.props & P_RA) || f.nb > NIR_MAXB)
	{
		nir_fail(f, "x64_emit: needs ra");
		return false;
	}
	//layout : the entry , the body , then the exit blocks
	u32 k = 0;
	for (u32 pass = 0; pass < 2; pass++)
		for (u32 i = 0; i < f.nb; i++)
		{
			bool cold = i != 0 && (f.b[i].fl & BF_EXIT);
			if (cold == (pass == 1))
			{
				E.pos[i] = (u16)k;
				E.order[k++] = (u16)i;
			}
		}
	//sizing run into a buffer w/o room
	u8 none[1];
	cbuf dc;
	cb_init(dc, none, 0, b.cb.at + b.cb.len);
	E.c = &dc;
	E.dry = true;
	E.longonly = true;
	memset(E.nsz, 0, sizeof(u32) * f.nn);
	bool ok = e_run(E);
	E.dry = false;
	if (!ok)
	{
		if (!f.fail)
			nir_fail(f, "x64_emit: sizing failed");
		return false;
	}
	for (u32 pass = 0; pass < 2; pass++)
	{
		E.longonly = pass == 1;
		E.c = &b.cb;
		ok = e_run(E);
		if (ok || f.fail || pass == 1)
			break;
		//a short branch didn't reach (a site past its bound) : again , every branch long
		rt_abort(b);
		if (!rt_begin(b, f, b.rfl))
		{
			nir_fail(f, "x64_emit: no room for the retry");
			return false;
		}
	}
	if (!ok)
	{
		if (!f.fail)
			nir_fail(f, "x64_emit: a branch out of reach");
		return false;
	}
	x64_st.blocks++;
	x64_st.bytes += b.cb.len;
	//NGC_JIT_DUMP=x64_emit : the body (before rt_end's tails and records)
	if (jit_dump_on("x64_emit") && !b.cb.oflow)
	{
		static char dis[64 * 1024];
		printf("---- x64_emit @%08X : %u bytes\n%s", f.pc0, b.cb.len, jit_dis(b.cb.p, b.cb.len, b.cb.at, dis, sizeof(dis)));
	}
	//an overflowed buffer : rt_end refuses it
	return true;
}
