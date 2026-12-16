//irint : the M-IR interpreter (see irint.h)
#include "irint.h"
#include "passes.h"
#include "cpu_irint.h"
#include "gc/gc_context.h"
#include "gc/cpu_if.h"
#include "gc/mem/gmem.h"
#include "gc/gekko/cpu_ops.h"

//the interpreter's switches (gekko_int.cpp)
extern bool int_stop_on_self_branch;
extern bool int_exact_events;

irint_rstats irint_rst;

struct irx
{
	u64 v[NIR_MAXN][2];
	u64 syn[S_SYN_END - S_SYN0];//synthetic names , the region frame
};

irx* irx_new()
{
	irx* x = (irx*)malloc(sizeof(irx));
	verify(x != 0);
	memset(x, 0, sizeof(irx));
	return x;
}

void irx_free(irx* x)
{
	free(x);
}

u64 irint_val(irx& x, u32 id, u32 res)
{
	return x.v[id][res & 1];
}

u64 ty_mask(u32 ty, u64 v)
{
	switch (ty)
	{
	case T_I1:
		return v & 1;
	case T_I8:
		return v & 0xFF;
	case T_I16:
		return v & 0xFFFF;
	case T_I32:
	case T_F32:
		return v & 0xFFFFFFFF;
	case T_CR4:
		return v & 0xF;
	}
	return v;
}

static u64 sload(irx& x, u32 s)
{
	if (s >= S_SYN0)
		return x.syn[s - S_SYN0];
	return slot_ld(s);
}

u64 irint_opnd(irx& x, const nfn& f, opnd o, u32 ty)
{
	u64 v = 0;
	switch (okind(o))
	{
	case K_VAL:
		v = x.v[val_id(o)][val_res(o)];
		break;
	case K_IMM:
		v = (u64)(s64)imm_val(o);
		break;
	case K_POOL:
		v = f.pool[pool_idx(o)];
		break;
	case K_SLOT:
		v = sload(x, slot_of(o));
		break;
	case K_BLK:
		v = blk_id(o);
		break;
	case K_EXT:
		v = opay(o) & 0xFFFF;
		break;
	case K_HREG:
		//h level only , the validator keeps it out
		verify(false);
		break;
	}
	return ty_mask(ty, v);
}

//---- time ----
//the charged guest block : its end (the cycle after its last insn) and length
struct itime
{
	u64 end;
	u32 len;
};

static void set_dc(gc_context* c, u64 end)
{
	u64 n = c->snext;
	if (n >= end)
		c->dc = (s32)(n - end > 0x7FFFFFFF ? 0x7FFFFFFF : n - end);
	else
		c->dc = -(s32)(end - n > 0x7FFFFFFF ? 0x7FFFFFFF : end - n);
}

//insns of the guest block starting at ginsn g0 (ofs counts up from 0 in each)
static u32 g_len(const nfn& f, u32 g0)
{
	if (g0 >= f.ng)
		return 0;
	u32 n = 1;
	while (g0 + n < f.ng && f.g[g0 + n].ofs == f.g[g0].ofs + n)
		n++;
	return n;
}

//the insn of node id : sched_cyc = its cycle (end - rem) , pc / npc
static INLINE bool at_insn(gc_context* c, const nfn& f, u32 id, const itime& t)
{
	u32 gi = f.gidx[id];
	if (gi == NIR_NOGI)
		return false;
	const ginsn& g = f.g[gi];
	c->scyc = t.end - t.len + g.ofs;
	c->pc = g.gpc;
	c->npc = g.gpc + 4;
	return true;
}

//after it ran : the block end follows a helper's time
static INLINE void after_insn(gc_context* c, const nfn& f, u32 id, itime& t)
{
	const ginsn& g = f.g[f.gidx[id]];
	t.end = c->scyc + t.len - g.ofs;
	c->scyc = t.end;
	set_dc(c, t.end);
}

//leaving (exit , branch , exception) after node id's insn : the insns after it are refunded
static INLINE void refund(gc_context* c, const nfn& f, u32 id, const itime& t)
{
	u32 gi = f.gidx[id];
	if (gi == NIR_NOGI)
		return;
	c->scyc = t.end - t.len + f.g[gi].ofs + 1;
}

static u32 pred_ix(const nfn& f, u32 b, u32 p)
{
	const irb& k = f.b[b];
	for (u32 i = 0; i < k.npred; i++)
		if (f.pred[k.pred_ofs + i] == p)
			return i;
	verify(false);
	return 0;
}

//---- entry guard failed : the guest block at ctx.pc by the interpreter (gekko_int.cpp's loop body) ----
u32 irint_interp_blk()
{
	gc_context* c = gc_ctx();
	c->ileft = int_exact_events ? 1 : GISA_BLK_CAP;
	for (;;)
	{
		u32 op = g_fetch32(c->pc);
		if (op == 0x48000000)
		{
			if (int_stop_on_self_branch)
				return EK_STOPB;
			c->npc = c->pc;
			c->scyc += 1;
			break;
		}
		c->npc = c->pc + 4;
		cpu_op_table[gisa::decode(op)](op);
		c->pc = c->npc;
		c->scyc += 1;
		if (--c->ileft == 0)
			break;
	}
	return EK_PRECOND;
}

static u32 guard_failed(const nfn& f)
{
	irint_rst.guard_fails++;
	if (ctrack_guard_failed(f.pc0))
		irint_cache_drop();
	return irint_interp_blk();
}

u32 irint_run(irx& x, const nfn& f)
{
	gc_context* c = gc_ctx();
	u32 b = 0, pb = NIR_NOBLK;
	itime t = { c->scyc, 0 };
	bool first = true;
	for (;;)
	{
		const irb& k = f.b[b];
		u32 i = k.seq_beg, e = i + k.seq_len;
		//phis read their edge's values all at once , then write
		if (i < e && f.n[f.seq[i]].op == OP_phi)
		{
			verify(pb != NIR_NOBLK);
			u32 pi = pred_ix(f, b, pb);
			static u64 tv[NIR_MAXN];
			u32 np = 0;
			for (u32 j = i; j < e && f.n[f.seq[j]].op == OP_phi; j++)
			{
				const irn& n = f.n[f.seq[j]];
				tv[np++] = irint_opnd(x, f, list_at(f, pool_idx(n.a[0]), pi), n.ty);
			}
			for (u32 j = 0; j < np; j++)
				x.v[f.seq[i + j]][0] = tv[j];
			i += np;
		}
		u32 nb = NIR_NOBLK;
		for (; i < e; i++)
		{
			u32 id = f.seq[i];
			const irn& n = f.n[id];
			switch (n.op)
			{
			case OP_nop:
			case OP_phi:
				break;
			case OP_gblk: {
				//a guest block head : the event test (not where the region was entered) , then the charge
				if (!first && c->scyc >= c->snext)
				{
					c->pc = c->npc = f.aux[id];
					return EK_EVENT;
				}
				first = false;
				u32 gi = f.gidx[id];
				t.len = gi == NIR_NOGI ? 0 : g_len(f, gi);
				t.end = c->scyc + t.len;
				c->scyc = t.end;
				set_dc(c, t.end);
				break;
			}
			case OP_ld_slot:
				x.v[id][0] = ty_mask(n.ty, sload(x, slot_of(n.a[0])));
				break;
			case OP_st_slot: {
				u32 s = slot_of(n.a[0]);
				u64 v = irint_opnd(x, f, n.a[1], n.ty);
				if (s >= S_SYN0)
					x.syn[s - S_SYN0] = v;
				else
					slot_st(s, v);
				break;
			}
			case OP_interp: {
				u32 gi = f.gidx[id];
				verify(gi != NIR_NOGI);
				at_insn(c, f, id, t);
				c->exc_taken = 0;
				cpu_op_table[f.g[gi].gop](f.aux[id]);
				if (c->exc_taken)
				{
					c->scyc += 1;
					c->pc = c->npc;
					return EK_EXC;
				}
				after_insn(c, f, id, t);
				break;
			}
			case OP_br:
				refund(c, f, id, t);
				nb = blk_id(n.a[0]);
				break;
			case OP_cbr:
				refund(c, f, id, t);
				nb = irint_opnd(x, f, n.a[0], T_I1) ? blk_id(n.a[1]) : blk_id(n.a[2]);
				break;
			case OP_exit: {
				refund(c, f, id, t);
				c->pc = c->npc = f.aux[id];
				u32 ek = (u32)imm_val(n.a[0]);
				return ek == EK_PRECOND ? guard_failed(f) : ek;
			}
			case OP_exit_npc:
				refund(c, f, id, t);
				c->pc = c->npc;
				return (u32)imm_val(n.a[0]);
			case OP_exit_ind:
				refund(c, f, id, t);
				c->pc = c->npc = (u32)irint_opnd(x, f, n.a[0], T_I32);
				return (u32)imm_val(n.a[1]);
			default: {
				const op_info& o = kOps[n.op];
				if (!o.eval)
				{
					printf("irint: %s has no eval\n", o.name);
					verify(false);
				}
				bool tm = (o.fl & (OF_TIME | OF_MEMR | OF_MEMW | OF_CALL)) && at_insn(c, f, id, t);
				u64 a[3] = { 0, 0, 0 };
				for (u32 j = 0; j < o.na; j++)
					a[j] = irint_opnd(x, f, n.a[j], o.at[j] == T_ANY ? n.ty : o.at[j]);
				u64 r[2] = { 0, 0 };
				if (o.fl & OF_TRAP)
					c->exc_taken = 0;
				o.eval(r, a, f.aux[id]);
				x.v[id][0] = ty_mask(res_ty(n, 0), r[0]);
				x.v[id][1] = ty_mask(res_ty(n, 1), r[1]);
				if ((o.fl & OF_TRAP) && c->exc_taken)
				{
					if (tm)
						c->scyc += 1;
					else
						refund(c, f, id, t);
					c->pc = c->npc;
					return EK_EXC;
				}
				if (tm)
					after_insn(c, f, id, t);
				break;
			}
			}
			if (nb != NIR_NOBLK)
				break;
		}
		//a block w/o a terminator is a validator error
		verify(nb != NIR_NOBLK);
		pb = b;
		b = nb;
	}
}
