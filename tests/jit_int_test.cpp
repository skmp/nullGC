//integer lifters (src/gc/jit/lift_int.cpp , ops_int.def) : every op lifts w/o interp , the op fuzz against the
//interpreter w/ edge values (register aliasing , rA 0 , rlw* shift / clear / rotate forms , divide edges , carry
//chains) on every lifting profile plus slot mode , straight line sequences , fold on emit , the text form . the cr
//logic ops (lift_brls') are in the lists too , as cr0 / cmp consumers
#include "unit.h"
#include "jit_fuzz.h"
#include "gc/gc_context.h"
#include "gc/mem/gmem.h"
#include "gc/jit/lift.h"
#include "gc/jit/region.h"
#include "gc/jit/irint.h"
#include "gc/gekko/cpu_ops.h"

using namespace gisa;

static const u16 int_ops[] = { GOP_addi, GOP_addis, GOP_mulli, GOP_addic, GOP_addic_dot, GOP_subfic, GOP_ori, GOP_oris, GOP_xori, GOP_xoris, GOP_andi_dot, GOP_andis_dot, GOP_cmp, GOP_cmpi, GOP_cmpl, GOP_cmpli, GOP_addx, GOP_subfx, GOP_addcx, GOP_subfcx, GOP_addex, GOP_addzex, GOP_addmex, GOP_subfex, GOP_subfzex, GOP_subfmex, GOP_negx, GOP_mullwx, GOP_mulhwx, GOP_mulhwux, GOP_divwx, GOP_divwux, GOP_andx, GOP_orx, GOP_xorx, GOP_andcx, GOP_orcx, GOP_nandx, GOP_norx, GOP_eqvx, GOP_slwx, GOP_srwx, GOP_srawx, GOP_srawix, GOP_cntlzwx, GOP_extsbx, GOP_extshx, GOP_rlwinmx, GOP_rlwnmx, GOP_rlwimix, GOP_crand, GOP_cror, GOP_crxor, GOP_crnand, GOP_crnor, GOP_creqv, GOP_crandc, GOP_crorc, GOP_mcrf };
#define NINT (sizeof(int_ops) / sizeof(int_ops[0]))

static const u32 edge[] = { 0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x80000001, 0xFFFF, 0xFFFF8000, 31, 32, 33, 63, 64, 0xFFFFFFE0 };

static u32 set5(u32 w, u32 lo, u32 v)
{
	return (w & ~(31u << lo)) | ((v & 31) << lo);
}
static bool is_cr(u32 g)
{
	return g >= GOP_crnor && g <= GOP_cror && g != GOP_rfi && g != GOP_isync;
}

//register aliasing , edge values , the rlw* special forms , divide edges
static void tw_int(u32 gop, u32* w, u32 it)
{
	gc_context* c = gc_ctx();
	if (desc(gop).flags & (F_LOAD | F_STORE))
		return;
	u32 x = *w;
	u32 k = fz_rnd() % 8;
	if (!is_cr(gop) && gop != GOP_mcrf)
	{
		//fields at 21 (rD/rS) 16 (rA) 11 (rB / SH)
		bool xform = has(gop, K_rB);
		if (k == 1 && xform)
			x = set5(x, 11, x >> 21);
		else if (k == 2)
			x = set5(x, 16, x >> 21);
		else if (k == 3 && xform)
			x = set5(x, 11, x >> 16);
		else if (k == 4)
			x = set5(x, 16, 0);
	}
	if (gop == GOP_rlwinmx || gop == GOP_rlwimix || gop == GOP_rlwnmx)
	{
		u32 n = fz_rnd() & 31, sh = n, mb = (x >> 6) & 31, me = (x >> 1) & 31;
		switch (fz_rnd() % 7)
		{
		case 0://slwi
			mb = 0;
			me = 31 - n;
			break;
		case 1://srwi
			sh = (32 - n) & 31;
			mb = n;
			me = 31;
			break;
		case 2://clrlwi / clrrwi
			sh = 0;
			break;
		case 3://rotlwi , full mask (mb = me + 1 wraps too)
			mb = 0;
			me = 31;
			break;
		case 4:
			mb = (me + 1) & 31;
			break;
		}
		if (gop != GOP_rlwnmx)
			x = set5(x, 11, sh);
		x = set5(set5(x, 6, mb), 1, me);
	}
	if (is_cr(gop) && k < 3)
		x = set5(x, 11, x >> 16);
	*w = x;
	//operand values
	u32 ra = (x >> 16) & 31, rb = (x >> 11) & 31, rs = (x >> 21) & 31;
	if (fz_rnd() & 1)
		c->gpr[ra] = edge[fz_rnd() % (sizeof(edge) / 4)];
	if (fz_rnd() & 1)
		c->gpr[rb] = edge[fz_rnd() % (sizeof(edge) / 4)];
	if (fz_rnd() & 1)
		c->gpr[rs] = edge[fz_rnd() % (sizeof(edge) / 4)];
	if ((gop == GOP_divwx || gop == GOP_divwux) && (it & 3) == 1)
	{
		c->gpr[ra] = 0x80000000;
		c->gpr[rb] = (fz_rnd() & 1) ? 0 : 0xFFFFFFFF;
	}
}

//lifted : no interp node , for every op on a few words
static int no_interp()
{
	int fails = 0;
	nir_arena* ar = nir_arena_new();
	nfn f;
	char err[256];
	for (u32 i = 0; i < NINT; i++)
	{
		for (u32 t = 0; t < 8; t++)
		{
			u32 w = fz_word(int_ops[i]);
			g_w32(FZ_PC & 0x01FFFFFF, w);
			g_w32((FZ_PC & 0x01FFFFFF) + 4, 0x48000000);
			f.ar = ar;
			rgn_form(f, FZ_PC, kIrintNoOpt, 0);
			if (!pm_run(f, kIrintNoOpt, err, sizeof(err)))
			{
				printf("jit_int : %s %08X : %s\n", desc(int_ops[i]).name, w, err);
				fails++;
				continue;
			}
			for (u32 s = 0; s < f.nseq; s++)
				if (f.n[f.seq[s]].op == OP_interp && f.gidx[f.seq[s]] == 0)
				{
					printf("jit_int : %s %08X went through interp\n", desc(int_ops[i]).name, w);
					fails++;
					break;
				}
		}
	}
	nir_arena_free(ar);
	return fails;
}

//lis r3,0x1234 ; ori r3,r3,0x5678 ; rlwinm r4,r3,8,0,23 : folded on emit to constants , the region round trips
static int fold_and_text()
{
	int fails = 0;
	nir_arena* ar = nir_arena_new();
	nfn f;
	f.ar = ar;
	char err[256];
	static const u32 code[] = { 0x3C601234, 0x60635678, 0x5464402E, 0x48000000 };
	for (u32 i = 0; i < 4; i++)
		g_w32((FZ_PC & 0x01FFFFFF) + i * 4, code[i]);
	rgn_form(f, FZ_PC, kIrintNoOpt, 0);
	if (!pm_run(f, kIrintNoOpt, err, sizeof(err)))
	{
		printf("jit_int : fold : %s\n", err);
		nir_arena_free(ar);
		return 1;
	}
	u32 nk = 0, nother = 0;
	for (u32 s = 0; s < f.nseq; s++)
	{
		u32 op = f.n[f.seq[s]].op;
		if (op == OP_const)
			nk += f.aux[f.seq[s]] == 0x12345678 || f.aux[f.seq[s]] == 0x34567800;
		else if (op == OP_or || op == OP_add || op == OP_slw || op == OP_rotlmask)
			nother++;
	}
	if (nk != 2 || nother)
	{
		printf("jit_int : lis/ori/rlwinm didn't fold (%u consts , %u ops)\n", nk, nother);
		nir_dump(f, stdout);
		fails++;
	}
	//text form of a region w/ every int op
	static u32 w[NINT + 1];
	for (u32 i = 0; i < NINT; i++)
		w[i] = fz_word(int_ops[i]);
	w[NINT] = 0x48000000;
	for (u32 i = 0; i <= NINT; i++)
		g_w32((FZ_PC & 0x01FFFFFF) + i * 4, w[i]);
	jit_profile p = kIrintNoOpt;
	p.max_insns = 255;
	rgn_form(f, FZ_PC, p, 0);
	static char b1[256 * 1024], b2[256 * 1024];
	if (!pm_run(f, p, err, sizeof(err)))
	{
		printf("jit_int : text : %s\n", err);
		fails++;
	}
	else
	{
		cfg_build(f);
		if (!nir_validate(f, err, sizeof(err)))
		{
			printf("jit_int : validate : %s\n", err);
			fails++;
		}
		nir_print(f, b1, sizeof(b1));
		nfn g;
		nfn_init(g, ar);
		strcpy(b2, b1);
		if (!nir_parse(g, b2, err, sizeof(err)))
		{
			printf("jit_int : parse : %s\n", err);
			fails++;
		}
		else
		{
			nir_print(g, b1, sizeof(b1));
			if (strcmp(b1, b2))
			{
				printf("jit_int : text round trip differs\n");
				fails++;
			}
		}
	}
	nir_arena_free(ar);
	return fails;
}

//dead flag bits (NF_NOCA / NF_NOOV / NF_NORC , set by P_gdead) : the gpr result is the interpreter's , a dead
//flag keeps its old value , a live one (cr0.so after a dead ov/so write too) is the interpreter's
static u8 force_fl;
static void force_run(nfn& f, const jit_profile& p)
{
	for (u32 i = 0; i < f.nn; i++)
		if (is_gop(f.n[i].op))
			f.n[i].fl |= force_fl;
}
static const jit_pass P_force = { "force", force_run, P_GIR, 0, 0 };
static const jit_pass* const pipe_force[] = { &P_force, &P_lift };
struct flags
{
	u32 gpr[32];
	u8 ca, ov, so, cr0;
};
static flags fl_take()
{
	gc_context* c = gc_ctx();
	flags x;
	memcpy(x.gpr, c->gpr, sizeof(x.gpr));
	x.ca = c->xer.ca;
	x.ov = c->xer.ov;
	x.so = c->xer.so;
	x.cr0 = (u8)(c->cr[0].bit0 << 3 | c->cr[0].bit1 << 2 | c->cr[0].bit2 << 1 | c->cr[0].bit3);
	return x;
}
static int dead_flags()
{
	int fails = 0;
	jit_profile p = kIrintNoOpt;
	p.name = "irint_force";
	p.pipe = pipe_force;
	p.npipe = 2;
	nir_arena* ar = nir_arena_new();
	irx* x = irx_new();
	nfn f;
	char err[256];
	static const u8 masks[] = { NF_NOCA, NF_NOOV, NF_NORC, NF_NOOV | NF_NORC, NF_NOCA | NF_NOOV | NF_NORC };
	gc_context* c = gc_ctx();
	for (u32 i = 0; i < NINT; i++)
	{
		u32 g = int_ops[i];
		if (is_cr(g) || g == GOP_mcrf || g == GOP_cmp || g == GOP_cmpi || g == GOP_cmpl || g == GOP_cmpli)
			continue;
		for (u32 it = 0; it < 200; it++)
		{
			force_fl = masks[it % 5];
			fz_state();
			u32 w = fz_word(g);
			tw_int(g, &w, it);
			if (decode(w) != g)
				continue;
			g_w32(FZ_PC & 0x01FFFFFF, w);
			g_w32((FZ_PC & 0x01FFFFFF) + 4, 0x48000000);
			c->pc = FZ_PC;
			c->npc = FZ_PC + 4;
			c->snext = c->scyc + 1000000;
			u8 ctx0[sizeof(gc_context)];
			memcpy(ctx0, c, sizeof(ctx0));
			flags s0 = fl_take();
			cpu_op_table[g](w);
			flags si = fl_take();
			memcpy(c, ctx0, sizeof(ctx0));
			p.max_insns = 1;
			f.ar = ar;
			rgn_form(f, FZ_PC, p, 0);
			if (!pm_run(f, p, err, sizeof(err)))
			{
				printf("jit_int : dead %s : %s\n", desc(g).name, err);
				fails++;
				break;
			}
			cfg_build(f);
			irint_run(*x, f);
			flags sj = fl_take();
			memcpy(c, ctx0, sizeof(ctx0));
			bool ok = memcmp(si.gpr, sj.gpr, sizeof(si.gpr)) == 0;
			ok = ok && sj.ca == ((force_fl & NF_NOCA) ? s0.ca : si.ca);
			ok = ok && sj.ov == ((force_fl & NF_NOOV) ? s0.ov : si.ov);
			ok = ok && sj.so == ((force_fl & NF_NOOV) ? s0.so : si.so);
			ok = ok && sj.cr0 == ((force_fl & NF_NORC) ? s0.cr0 : si.cr0);
			if (!ok)
			{
				printf("jit_int : dead 0x%X %08X (%s) : ca %u/%u/%u ov %u/%u/%u so %u/%u/%u cr0 %X/%X/%X (old/interp/irint)\n", force_fl, w, desc(g).name, s0.ca, si.ca, sj.ca, s0.ov, si.ov, sj.ov, s0.so, si.so, sj.so, s0.cr0, si.cr0, sj.cr0);
				if (++fails > 8)
					break;
			}
		}
	}
	irx_free(x);
	nir_arena_free(ar);
	return fails;
}

static int t_jit_int()
{
	int fails = no_interp() + fold_and_text() + dead_flags();
	static jit_profile slot = kIrintNoOpt;
	slot.name = "irint_slot";
	slot.slotmode = true;
	fz_cfg c;
	fz_default(c);
	c.iters = 400;
	c.prof[0] = &kIrintNoOpt;
	c.prof[1] = &kIrint;
	c.prof[2] = &kIrintFull;
	c.prof[3] = &slot;
	c.nprof = 4;
	c.tweak = tw_int;
	u32 bad = 0;
	for (u32 i = 0; i < NINT; i++)
		bad += fz_op(int_ops[i], c);
	//sequences : the int ops w/ a few loads / stores between them (values cross insns : ca chains , cr0 , so)
	static u32 ops[NINT + 4];
	u32 n = 0;
	for (u32 i = 0; i < NINT; i++)
		ops[n++] = int_ops[i];
	ops[n++] = GOP_lwz;
	ops[n++] = GOP_stw;
	ops[n++] = GOP_lbzu;
	ops[n++] = GOP_sth;
	c.iters = 150;
	for (u32 len = 2; len <= 64; len *= 2)
		bad += fz_seq(ops, n, len, c);
	//carry chains alone
	static const u32 ch[] = { GOP_addcx, GOP_addex, GOP_addzex, GOP_addmex, GOP_subfcx, GOP_subfex, GOP_subfzex, GOP_subfmex, GOP_addic, GOP_subfic, GOP_srawix };
	bad += fz_seq(ch, sizeof(ch) / 4, 16, c);
	printf("jit_int : %u ops , %u mismatches\n", (u32)NINT, bad);
	return fails + (int)bad;
}
UNIT_TEST(jit_int, t_jit_int);
