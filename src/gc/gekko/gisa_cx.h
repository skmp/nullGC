#pragma once
//gisa , the constexpr part : the encoding parser , the descriptor table , the decode tree builder ,
//typed compile time field access (fld<G,K>) . heavy for the compiler , include it only where needed
//(gisa.cpp , the dynarec front end , tests) , everything else uses gisa.h
//gcc 7 (ps3 ppu) safe : constexpr only , no string_view literals (sv below) , no continue/lambdas in constexpr
#include "gisa.h"

namespace gisa
{
//gcc 7 has no constexpr string_view from a literal , a tiny one
struct sv
{
	const char* p;
	u32 n;
	constexpr sv() : p(nullptr), n(0)
	{
	}
	template<u32 N>
	constexpr sv(const char (&s)[N]) : p(s), n(N - 1)
	{
	}
	constexpr sv(const char* s, u32 len) : p(s), n(len)
	{
	}
	constexpr char operator[](u32 i) const
	{
		return p[i];
	}
	constexpr bool eq(sv o) const
	{
		if (n != o.n)
			return false;
		for (u32 i = 0; i < n; i++)
		{
			if (p[i] != o.p[i])
				return false;
		}
		return true;
	}
};

struct fdesc
{
	sv name;
	u8 width;
	u8 cls;//fcls
	u8 role;//default role
};
//BI has no default role , ud() reads it only when the bo says so
constexpr fdesc ftab[K_COUNT] = {
	{ "rD", 5, C_GPR, R_WR },
	{ "rS", 5, C_GPR, R_RD },
	{ "rA", 5, C_GPR, R_RD },
	{ "rA0", 5, C_GPR0, R_RD },
	{ "rB", 5, C_GPR, R_RD },
	{ "fD", 5, C_FPR, R_WR },
	{ "fS", 5, C_FPR, R_RD },
	{ "fA", 5, C_FPR, R_RD },
	{ "fB", 5, C_FPR, R_RD },
	{ "fC", 5, C_FPR, R_RD },
	{ "crfD", 3, C_CRF, R_WR },
	{ "crfS", 3, C_CRF, R_RD },
	{ "crbD", 5, C_CRB, R_WR },
	{ "crbA", 5, C_CRB, R_RD },
	{ "crbB", 5, C_CRB, R_RD },
	{ "fsfD", 3, C_FSF, R_WR },
	{ "fsfS", 3, C_FSF, R_RD },
	{ "fsbD", 5, C_FSB, R_WR },
	{ "SIMM", 16, C_SIMM, 0 },
	{ "UIMM", 16, C_IMM, 0 },
	{ "d", 16, C_SIMM, 0 },
	{ "d12", 12, C_SIMM, 0 },
	{ "SH", 5, C_IMM, 0 },
	{ "MB", 5, C_IMM, 0 },
	{ "ME", 5, C_IMM, 0 },
	{ "NB", 5, C_IMM, 0 },
	{ "TO", 5, C_IMM, 0 },
	{ "BO", 5, C_IMM, 0 },
	{ "BI", 5, C_CRB, 0 },
	{ "BD", 14, C_SIMM, 0 },
	{ "LI", 24, C_SIMM, 0 },
	{ "Rc", 1, C_BIT, 0 },
	{ "OE", 1, C_BIT, 0 },
	{ "LK", 1, C_BIT, 0 },
	{ "AA", 1, C_BIT, 0 },
	{ "w", 1, C_BIT, 0 },
	{ "i", 3, C_GQR, R_RD },
	{ "L", 1, C_BIT, 0 },
	{ "CRM", 8, C_IMM, 0 },
	{ "FM", 8, C_IMM, 0 },
	{ "SR", 4, C_SR, 0 },
	{ "IMM", 4, C_IMM, 0 },
	{ "spr", 10, C_SPR, 0 },
	{ "tbr", 10, C_SPR, 0 },
};

//a throw reached in constant evaluation is a compile error that shows the message
constexpr u32 cx_fail(const char* msg)
{
	return msg ? throw msg : 0;
}

//one row -> op_desc . the encoding is msb first , space separated tokens :
//  0/1 runs : fixed bits , - runs : don't care bits , field names (ftab) w/ an optional role suffix
constexpr op_desc mk(sv name, sv pat, u32 flags, u32 mem, u32 vc)
{
	op_desc o{};
	o.name = name.p;
	o.flags = flags;
	o.mem = mem;
	o.vclass = (u8)vc;
	int pos = 32;
	u32 i = 0;
	while (i < pat.n)
	{
		while (i < pat.n && pat[i] == ' ')
			i++;
		u32 j = i;
		while (j < pat.n && pat[j] != ' ')
			j++;
		if (j == i)
			break;
		sv t(pat.p + i, j - i);
		i = j;
		if (t[0] == '-' || t[0] == '0' || t[0] == '1')
		{
			//literal / don't care run
			for (u32 c = 0; c < t.n; c++)
			{
				char ch = t[c];
				if (ch != '-' && ch != '0' && ch != '1')
					cx_fail("gisa: bad bit in a literal run");
				if (--pos < 0)
					cx_fail("gisa: encoding is more than 32 bits");
				if (ch != '-')
				{
					o.mask |= 1u << pos;
					o.key |= (u32)(ch == '1') << pos;
				}
			}
		}
		else
		{
			//field , '!' written only , '+' read and written
			u8 role = 0xFF;
			if (t[t.n - 1] == '!')
			{
				role = R_WR;
				t.n--;
			}
			else if (t[t.n - 1] == '+')
			{
				role = R_RD | R_WR;
				t.n--;
			}
			int k = -1;
			for (int f = 0; f < K_COUNT && k < 0; f++)
			{
				if (ftab[f].name.eq(t))
					k = f;
			}
			if (k < 0)
				cx_fail("gisa: unknown field name");
			if (o.nopr == 8)
				cx_fail("gisa: too many fields");
			if ((o.kinds >> k) & 1)
				cx_fail("gisa: field used twice");
			pos -= ftab[k].width;
			if (pos < 0)
				cx_fail("gisa: encoding is more than 32 bits");
			if (role == 0xFF)
				role = ftab[k].role;
			o.opr[o.nopr] = operand{ (u8)k, (u8)pos, role };
			o.nopr++;
			o.kinds |= (u64)1 << k;
			if (k == K_Rc)
				o.flags |= F_RC;
			if (k == K_OE)
				o.flags |= F_OE;
			if (k == K_LK)
				o.flags |= F_LKF;
			if (k == K_rA && (role & R_WR) && (flags & (F_LOAD | F_STORE)))
				o.mem |= MF_UPD;
			if (k == K_rB && (flags & (F_LOAD | F_STORE | F_CACHE)))
				o.mem |= MF_X;
		}
	}
	if (pos != 0)
		cx_fail("gisa: encoding is less than 32 bits");
	if ((o.mask >> 26) != 0x3F)
		cx_fail("gisa: primary opcode not fully fixed");
	if (((flags & (F_LOAD | F_STORE)) != 0) != ((mem & (MF_SIZE | MF_PSQ | MF_STR)) != 0))
		cx_fail("gisa: loads/stores need a MEM() column , others 0");
	o.prim = (u8)(o.key >> 26);
	//exceptions it may raise
	u32 tr = 0;
	if (flags & F_FPU)
		tr |= TR_FPU;
	if (flags & F_PRIV)
		tr |= TR_PRIV;
	if (flags & (F_PS | F_ILL))
		tr |= TR_PROG;
	if (flags & F_TRAP)
		tr |= TR_PROG;
	if (flags & F_SPR)
		tr |= TR_PRIV | TR_PROG;
	if (flags & F_FPSCR)
		tr |= TR_FPE;
	if ((mem & (MF_MULTI | MF_RESV | MF_EC | MF_CL)) || ((flags & F_FPU) && (flags & (F_LOAD | F_STORE))))
		tr |= TR_ALIGN;
	if (mem & MF_EC)
		tr |= TR_DSI;
	o.trap = (u8)tr;
	return o;
}

//the table , [GOP_INVALID] never matches . sc , mtmsr and rfi get the traps the generic rules don't see
constexpr op_table cx_build()
{
	op_table t = { {
#define X(n, m, p, f, mm, v) mk(m, p, f, mm, v),
#include "gisa_ops.def"
#undef X
	op_desc{ "invalid", 0, 1, 0, 0, V_LOWER, 0, 0, 0, {}, 0 },
	} };
	t.o[GOP_sc].trap = TR_SC;
	t.o[GOP_mtmsr].trap |= TR_FPE;
	t.o[GOP_rfi].trap |= TR_FPE;
	return t;
}
constexpr op_table cx_tab = cx_build();

//two rows that can match the same word is an error in the list
//(mask/key copied out first , gcc 7 is very slow indexing a big constexpr table in a loop)
struct cx_mk
{
	u32 m[GOP_COUNT], k[GOP_COUNT];
};
constexpr cx_mk cx_masks()
{
	cx_mk r{};
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		r.m[i] = cx_tab.o[i].mask;
		r.k[i] = cx_tab.o[i].key;
	}
	return r;
}
constexpr bool cx_no_overlap()
{
	cx_mk t = cx_masks();
	for (u32 a = 0; a < GOP_COUNT; a++)
	{
		for (u32 b = a + 1; b < GOP_COUNT; b++)
		{
			if (((t.k[a] ^ t.k[b]) & t.m[a] & t.m[b]) == 0)
				cx_fail("gisa: two opcodes overlap");
		}
	}
	return true;
}

//---- decode tree ----
//big working copy , dtables is the packed result
#define GISA_BMAXL 8192
#define GISA_BMAXN 512
struct dtree_big
{
	u16 root;
	u32 nlut, nnode;
	dnode node[GISA_BMAXN];
	u16 lut[GISA_BMAXL];
};

//(w & used) == val is a node's word set , its candidates are the ops that agree w/ it there
//(an op that leaves a used bit open is a candidate on both sides) . candidate lists are filtered copies in one pool
struct dwork
{
	u32 used, val, slot;//slot : lut index to patch , ~0 = root
	u32 off, n;//pool[off .. off+n)
};
struct dbuild
{
	dtree_big t;
	dwork stk[512];
	u16 pool[8192];
	u16 cnt[1025];
	u16 fill[1024];
};

//submask walk : the run values op o can take (fixed bits + every choice of its open bits)
constexpr u32 dsub_next(u32 sub, u32 fre)
{
	return (sub - 1) & fre;
}

//maxbits : widest table one node may index , replicate : widen runs over bits most candidates fix
constexpr dtree_big build_tree(const op_table& ops, u32 nops, u32 maxbits, bool replicate)
{
	dbuild b{};
	dtree_big& t = b.t;
	const u16 inv = (u16)nops;
	u32 ptop = 0;
	for (u32 i = 0; i < nops; i++)
		b.pool[ptop++] = (u16)i;
	u32 sp = 0;
	b.stk[sp++] = dwork{ 0, 0, ~0u, 0, nops };
	while (sp)
	{
		dwork w = b.stk[--sp];
		u32 n = w.n;
		u32 cm = ~w.used;
		for (u32 i = 0; i < n; i++)
			cm &= ops.o[b.pool[w.off + i]].mask;
		u16 res = inv;
		if (n == 1)
			res = b.pool[w.off];
		else if (n > 1)
		{
			//longest run of bits every candidate fixes (drk's ohv rule)
			u32 bs = 0, bl = 0;
			u32 s = 0;
			while (s < 32)
			{
				if (!((cm >> s) & 1))
					s++;
				else
				{
					u32 e = s;
					while (e < 32 && ((cm >> e) & 1))
						e++;
					if (e - s > bl)
					{
						bl = e - s;
						bs = s;
					}
					s = e;
				}
			}
			//widen over neighbour bits at least half the candidates fix (OE , Rc , xo bit 10) ,
			//an op that leaves such a bit open is copied into both halves instead of costing a level
			if (replicate && bl)
			{
				bool more = true;
				while (more)
				{
					more = false;
					u32 nb = bs + bl;
					if (bl < maxbits && nb < 32 && !((w.used >> nb) & 1))
					{
						u32 c = 0;
						for (u32 i = 0; i < n; i++)
							c += (ops.o[b.pool[w.off + i]].mask >> nb) & 1;
						if (c * 2 >= n)
						{
							bl++;
							more = true;
						}
					}
				}
				more = true;
				while (more)
				{
					more = false;
					if (bl < maxbits && bs > 0 && !((w.used >> (bs - 1)) & 1))
					{
						u32 c = 0;
						for (u32 i = 0; i < n; i++)
							c += (ops.o[b.pool[w.off + i]].mask >> (bs - 1)) & 1;
						if (c * 2 >= n)
						{
							bs--;
							bl++;
							more = true;
						}
					}
				}
			}
			if (bl == 0)
				cx_fail("gisa: cannot split candidates (overlap)");
			if (bl > maxbits)
			{
				//keep the high bits , xo fields grow down from bit 10
				bs += bl - maxbits;
				bl = maxbits;
			}
			if (t.nnode == GISA_BMAXN)
				cx_fail("gisa: GISA_BMAXN too small");
			u32 ni = t.nnode++;
			u32 base = t.nlut;
			u32 ent = 1u << bl;
			t.nlut += ent;
			if (t.nlut > GISA_BMAXL)
				cx_fail("gisa: GISA_BMAXL too small");
			t.node[ni] = dnode{ (u8)bs, (u8)bl, (u16)base, (1u << bl) - 1 };
			res = (u16)(GISA_NODE | ni);
			u32 run = (ent - 1) << bs;
			//bucket sizes , then a counting sort of the candidates into the pool
			for (u32 v = 0; v <= ent; v++)
				b.cnt[v] = 0;
			for (u32 i = 0; i < n; i++)
			{
				const op_desc& o = ops.o[b.pool[w.off + i]];
				u32 fix = (o.key & o.mask & run) >> bs;
				u32 fre = (~o.mask & run) >> bs;
				u32 sub = fre;
				bool go = true;
				while (go)
				{
					b.cnt[(fix | sub) + 1]++;
					go = sub != 0;
					sub = dsub_next(sub, fre);
				}
			}
			for (u32 v = 0; v < ent; v++)
				b.cnt[v + 1] += b.cnt[v];
			u32 off = ptop;
			ptop += b.cnt[ent];
			if (ptop > 8192)
				cx_fail("gisa: candidate pool too small");
			for (u32 v = 0; v < ent; v++)
				b.fill[v] = 0;
			for (u32 i = 0; i < n; i++)
			{
				u16 id = b.pool[w.off + i];
				const op_desc& o = ops.o[id];
				u32 fix = (o.key & o.mask & run) >> bs;
				u32 fre = (~o.mask & run) >> bs;
				u32 sub = fre;
				bool go = true;
				while (go)
				{
					u32 v = fix | sub;
					b.pool[off + b.cnt[v] + b.fill[v]] = id;
					b.fill[v]++;
					go = sub != 0;
					sub = dsub_next(sub, fre);
				}
			}
			for (u32 v = 0; v < ent; v++)
			{
				u32 c = b.cnt[v + 1] - b.cnt[v];
				if (c <= 1)
					t.lut[base + v] = c ? b.pool[off + b.cnt[v]] : inv;
				else
				{
					if (sp == 512)
						cx_fail("gisa: work stack too small");
					b.stk[sp++] = dwork{ w.used | run, w.val | (v << bs), base + v, off + b.cnt[v], c };
				}
			}
		}
		if (w.slot == ~0u)
			t.root = res;
		else
			t.lut[w.slot] = res;
	}
	return t;
}

//the knobs the tables are built w/
#define GISA_TREE_MAXBITS 10
#define GISA_TREE_REPL true

//packs a built tree + the mask/key arrays
constexpr dtables pack_tree(const dtree_big& t, const op_table& ops)
{
	dtables tb{};
	if (t.nlut > GISA_MAXL || t.nnode > GISA_MAXN)
		cx_fail("gisa: raise GISA_MAXL/GISA_MAXN");
	//decode() indexes lut[op >> 26] w/o looking at the root
	const dnode& r = t.node[t.root & ~GISA_NODE];
	if (!(t.root & GISA_NODE) || r.shift != 26 || r.bits != 6 || r.base != 0)
		cx_fail("gisa: the root must split the primary opcode at lut[0]");
	tb.root = t.root;
	tb.nlut = t.nlut;
	tb.nnode = t.nnode;
	for (u32 i = 0; i < t.nnode; i++)
		tb.node[i] = t.node[i];
	for (u32 i = 0; i < t.nlut; i++)
		tb.lut[i] = t.lut[i];
	//bits each node's entries were reached by (a node has one parent) , leaves whose op fixes nothing
	//outside them need no mask/key check , the rest get GISA_CHK
	u32 path[GISA_MAXN] = {};
	path[t.root & ~GISA_NODE] = r.msk << r.shift;
	for (u32 i = 0; i < t.nnode; i++)
	{
		//parents come first (a node is numbered when its bucket is split , after the parent)
		const dnode& n = t.node[i];
		u32 pm = path[i];
		if (!pm)
			cx_fail("gisa: node w/o a parent before it");
		for (u32 v = 0; v <= n.msk; v++)
		{
			u32 e = tb.lut[n.base + v];
			if (e & GISA_NODE)
			{
				if (i != (t.root & ~GISA_NODE))
					cx_fail("gisa: a second node level , decode() walks one");
				const dnode& c = t.node[e & ~GISA_NODE];
				path[e & ~GISA_NODE] = pm | (c.msk << c.shift);
			}
			else if (e != GOP_INVALID && (ops.o[e].mask & ~pm))
				tb.lut[n.base + v] = (u16)(e | GISA_CHK);
		}
	}
	for (u32 i = 0; i <= GOP_COUNT; i++)
	{
		tb.mk[i].mask = ops.o[i].mask;
		tb.mk[i].key = ops.o[i].key;
		tb.endb[i] = (ops.o[i].flags & F_ENDBLK) ? 1 : i == GOP_mtspr ? 2
		                                                              : 0;
	}
	//the root , packed . decode() walks one level , below the root only leaves
	for (u32 i = 0; i < 64; i++)
	{
		u32 e = tb.lut[i];
		tb.l1[i].e = (u16)e;
		if (e & GISA_NODE)
		{
			const dnode& n = tb.node[e & ~GISA_NODE];
			tb.l1[i].e = (u16)(GISA_NODE | n.base);
			tb.l1[i].shift = n.shift;
			tb.l1[i].msk = n.msk;
		}
	}
	return tb;
}

constexpr u32 cx_decode(const dtables& tb, u32 op)
{
	u32 e = tb.root;
	while (e & GISA_NODE)
	{
		const dnode& n = tb.node[e & ~GISA_NODE];
		e = tb.lut[n.base + ((op >> n.shift) & n.msk)];
	}
	if (e & GISA_CHK)
	{
		e &= ~GISA_CHK;
		if ((op & tb.mk[e].mask) != tb.mk[e].key)
			e = GOP_INVALID;
	}
	return e;
}
//every key decodes to its own op , w/ the open bits clear and set
constexpr bool cx_self_check(const dtables& tb)
{
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		if (cx_decode(tb, cx_tab.o[i].key) != i || cx_decode(tb, cx_tab.o[i].key | ~cx_tab.o[i].mask) != i)
			return false;
	}
	return true;
}

//---- typed fields ----
constexpr int cx_slot(u32 id, u32 k)
{
	int s = -1;
	for (u32 i = 0; i < cx_tab.o[id].nopr; i++)
	{
		if (cx_tab.o[id].opr[i].kind == k)
			s = (int)i;
	}
	return s;
}
//fld<GOP_addx , K_rD>(op) : position and width are constants , a field the op doesn't encode doesn't compile
template<u32 G, u32 K>
constexpr u32 fld(u32 op)
{
	static_assert(G < GOP_COUNT && K < K_COUNT, "gisa: bad op/field");
	static_assert(cx_slot(G, K) >= 0, "gisa: op has no such field");
	constexpr u32 lo = cx_tab.o[G].opr[cx_slot(G, K) < 0 ? 0 : cx_slot(G, K)].lo;
	constexpr u32 w = ftab[K].width;
	return ftab[K].cls == C_SIMM ? (u32)((s32)((op >> lo) << (32 - w)) >> (32 - w)) : (op >> lo) & ((1u << w) - 1);
}
}// namespace gisa
