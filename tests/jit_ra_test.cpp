//ra module : the register allocator (src/gc/jit/ra.h) . the validator's negatives on hand written H regions , ra on
//adversarial regions (pressure , calls , fixed / tied registers , remat , homes , sites mid block , state maps) ,
//random H regions on kX64 and on a tiny description (6 gprs , 2 xmms : eviction everywhere) , then select's output
//of random guest programs w/ loops (out of ssa , every block) . each result is checked three ways : nir_validate
//(h_validate : classes , fixed , tied) , ra_validate (the dataflow) and against the region before ra (every operand
//of an original node still names its original value through the reloads / copies ra put in)
#include "unit.h"
#include "jit_fuzz.h"
#include "gc/gc_context.h"
#include "gc/mem/gmem.h"
#include "gc/jit/nir.h"
#include "gc/jit/hreg.h"
#include "gc/jit/x64_regs.h"
#include "gc/jit/region.h"
#include "gc/jit/passes.h"
#include "gc/jit/x64.h"
#include "gc/jit/x64_enc.h"
#include "gc/jit/ra.h"
#include "gc/jit/jit.h"
#include "gc/jit/rt.h"
#include "gc/gc.h"
#include "platform/plat.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

static nir_arena* ar;
static char err[256];
static char buf[256 * 1024];

//a small host : 6 gprs (the fixed ones of the rows + rbx callee saved) , 2 xmms
#define TINY_G ((1u << X_RAX) | (1u << X_RCX) | (1u << X_RDX) | (1u << X_RSI) | (1u << X_RDI) | (1u << X_RBX))
static const hdesc kTiny = {
	"tiny",
	HT_X64,
	2,
	2,
	{ { "gpr", 16, TINY_G, 1u << X_RBX }, { "xmm", 16, 3, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
	{ { "g", 0, 1, 16, x64_gname }, { "x", 1, 1, 16, x64_xname }, { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
	{ HC_NONE, X64C_G, X64C_G, X64C_G, X64C_G, X64C_G, X64C_X, X64C_X, X64C_X, X64C_G, X64C_G, HC_NONE, HC_NONE },
	(X64C_G << 5) | X_R15,
	(X64C_G << 5) | X_RSP,
	{ HR_NONE, (X64C_X << 5) | 15, HR_NONE, HR_NONE },
	64
};

//---- the region before ra , and the check against it ----
struct presnap
{
	u32 nn, nseq;
	irn n[NIR_MAXN];
	u32 aux[NIR_MAXN];
	u16 seq[NIR_MAXSEQ];
};
static presnap* pre;

static void snap(const nfn& f)
{
	pre->nn = f.nn;
	pre->nseq = f.nseq;
	memcpy(pre->n, f.n, f.nn * sizeof(irn));
	memcpy(pre->aux, f.aux, f.nn * sizeof(u32));
	memcpy(pre->seq, f.seq, f.nseq * sizeof(u16));
}

//the original value a post ra operand stands for (through copies , fills , refills) ; a remat clone : ~0 , *cl the clone
static opnd orig_of(const nfn& f, opnd o, u32* cl)
{
	for (u32 t = 0; t < 64 && (f.n[val_id(o)].fl & NF_RA); t++)
	{
		u32 id = val_id(o);
		if (f.n[id].op == OP_h_const || okind(f.aux[id]) != K_VAL)
		{
			*cl = id;
			return ~0u;
		}
		o = f.aux[id];
	}
	return o & (0xFFFF | OV_RES1);
}

static bool orig_ok(const nfn& f, char* e, u32 cap)
{
	//the original nodes in order , each either kept or dropped (an unused remat / load)
	u32 k = 0;
	for (u32 i = 0; i < f.nseq; i++)
	{
		u32 id = f.seq[i];
		if (id >= pre->nn)
		{
			if (!(f.n[id].fl & NF_RA))
				return snprintf(e, cap, "%%%u: a new node w/o NF_RA", id), false;
			continue;
		}
		while (k < pre->nseq && pre->seq[k] != id)
		{
			const irn& d = pre->n[pre->seq[k]];
			if (d.op != OP_h_const && d.op != OP_h_ldctx)
				return snprintf(e, cap, "%%%u %s: gone", pre->seq[k], op_name(d.op)), false;
			k++;
		}
		if (k == pre->nseq)
			return snprintf(e, cap, "%%%u: out of order", id), false;
		k++;
		const irn& a = f.n[id];
		const irn& b = pre->n[id];
		if (a.op != b.op || a.ty != b.ty || f.aux[id] != pre->aux[id])
			return snprintf(e, cap, "%%%u: changed", id), false;
		for (u32 j = 0; j < 3; j++)
		{
			opnd x = a.a[j], y = b.a[j];
			if (okind(x) != okind(y))
				return snprintf(e, cap, "%%%u operand %u: kind changed", id, j), false;
			if (okind(x) != K_VAL)
			{
				if (x != y)
					return snprintf(e, cap, "%%%u operand %u changed", id, j), false;
				continue;
			}
			u32 ci = 0;
			opnd o = orig_of(f, x, &ci);
			opnd w = y & (0xFFFF | OV_RES1);
			if (o == ~0u)
			{
				//a remat clone : the original names the same constant
				const irn& r = f.n[ci];
				const irn& q = pre->n[val_id(w)];
				if (r.op != OP_h_const || q.op != OP_h_const || r.ty != q.ty || r.a[0] != q.a[0] || f.aux[ci] != pre->aux[val_id(w)])
					return snprintf(e, cap, "%%%u operand %u: a clone of another constant", id, j), false;
			}
			else if (o != w)
				return snprintf(e, cap, "%%%u operand %u: %%%u , was %%%u", id, j, val_id(o), val_id(w)), false;
		}
	}
	return true;
}

static void dump(const nfn& f)
{
	nir_print(f, buf, sizeof(buf));
	printf("%s", buf);
}

//ra + every check , false (+ the region printed) on a problem
static bool ra_chk(nfn& f, const hdesc& d, bool quiet = false)
{
	snap(f);
	f.hd = &d;
	if (!ra_run(f, d))
	{
		if (!quiet)
			printf("  ra: %s\n", nir_fail_msg(f));
		return false;
	}
	cfg_build(f);
	bool ok = true;
	if (!nir_validate(f, err, sizeof(err)))
	{
		printf("  nir_validate: %s\n", err);
		ok = false;
	}
	else if (!ra_validate(f, d, err, sizeof(err)))
	{
		printf("  ra_validate: %s\n", err);
		ok = false;
	}
	else if (!orig_ok(f, err, sizeof(err)))
	{
		printf("  vs the region before ra: %s\n", err);
		ok = false;
	}
	if (!ok)
		dump(f);
	return ok;
}

static bool parse(nfn& f, const char* t)
{
	nfn_init(f, ar);
	if (!nir_parse(f, t, err, sizeof(err)))
	{
		printf("  parse: %s\n", err);
		return false;
	}
	cfg_build(f);
	return true;
}

//---- building H regions ----
static nfn F;
static void hb_begin(u32 nb, const hdesc& d = kX64)
{
	nfn_init(F, ar);
	F.pc0 = 0x80003100;
	for (u32 b = 0; b < nb; b++)
		nir_blk(F, 0x80003100 + b * 0x40);
	nb_begin(F);
	nb_at(F, 0);
	F.props = P_HIR;
	F.hd = &d;
}
static u16 H(u16 op, u32 ty, opnd a0 = 0, opnd a1 = 0, opnd a2 = 0, u32 aux = 0)
{
	//a store's type is its value's
	if (op == OP_h_stctx && ty == T_NONE)
		ty = okind(a1) == K_VAL ? res_ty(F.n[val_id(a1)], val_res(a1)) : (u32)T_I32;
	//a compare's its operands'
	if ((op == OP_x64_cmp || op == OP_x64_test || op == OP_x64_bt) && ty == T_NONE)
		ty = okind(a0) == K_VAL ? res_ty(F.n[val_id(a0)], val_res(a0)) : (u32)T_I32;
	return nb_add(F, op, (u8)ty, a0, a1, a2, aux, NIR_NOGI);
}
static opnd V(u32 id)
{
	return mk_val(id, 0);
}
static bool hb_end()
{
	nb_end(F);
	cfg_build(F);
	if (!nir_validate(F, err, sizeof(err)))
	{
		printf("  pre ra region: %s\n", err);
		dump(F);
		return false;
	}
	return true;
}
static u32 reg_of(const nfn& f, u32 id)
{
	return f.hreg[id][0];
}
static u32 count_op(const nfn& f, u32 op)
{
	u32 n = 0;
	for (u32 i = 0; i < f.nseq; i++)
		n += f.n[f.seq[i]].op == op;
	return n;
}
//the register of the original value a node's operand k names now
static u32 opreg(const nfn& f, u32 id, u32 k)
{
	opnd o = f.n[id].a[k];
	return f.hreg[val_id(o)][val_res(o)];
}

//---- the contract , select's form ----
static const char* pre_txt =
"rgn @80003100 mtag=0x0000 props=0x82 host=x64\n"
"b0 @80003100 succ=-,-\n"
"  %0 = h_gblk aux=0x80003100\n"
"  %1:i32 = h_ldctx r3\n"
"  %2:i32 = h_ldctx r4\n"
"  %3:i32 = x64_add %1, %2\n"
"  %4:i32 = h_stctx r3, %3\n"
"  %5 = h_exit #0\n";

static void t_contract()
{
	nfn f;
	CHECK(parse(f, pre_txt));
	CHECK(ra_chk(f, kX64));
	CHECK(f.props & P_RA);
	//tied : the sum in %1's register , both loads die at the add
	CHECK(reg_of(f, 3) == reg_of(f, 1) && reg_of(f, 1) != reg_of(f, 2));
	CHECK((f.n[3].a[0] & OV_KILL) && (f.n[3].a[1] & OV_KILL) && (f.n[4].a[1] & OV_KILL));
	CHECK(f.nspill == 0);
	//text round trip of the allocated region
	nir_print(f, buf, sizeof(buf));
	nfn g;
	CHECK(parse(g, buf));
	static char b2[4096];
	nir_print(g, b2, sizeof(b2));
	CHECK(strcmp(buf, b2) == 0);
	g.props |= P_RA;
	CHECK(ra_validate(g, kX64, err, sizeof(err)));
}

//---- the validator's negatives ----
struct vneg
{
	const char* txt;
	const char* want;//in the message
};
#define VH "rgn @80003100 mtag=0x0000 props=0x182 host=x64 nspill=1\nb0 @80003100 succ=-,-\n"
static const vneg vnegs[] = {
	//the good one
	{ VH "  %0:i32 = h_ldctx r3 hr=rbx\n  %1:i32 = h_copy %0 hr=rdi\n  %2:i32 = x64_evcall %1^ hr=rax\n  %3:i32 = h_stctx r5, %2^\n  %4:i32 = h_stctx r6, %0^\n  %5 = h_exit #0\n", 0 },
	//rcx doesn't survive the call
	{ VH "  %0:i32 = h_ldctx r3 hr=rcx\n  %1:i32 = h_copy %0 hr=rdi\n  %2:i32 = x64_evcall %1^ hr=rax\n  %3:i32 = h_stctx r5, %2^\n  %4:i32 = h_stctx r6, %0^\n  %5 = h_exit #0\n", "clobbered" },
	//two values in one register
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_ldctx r4 hr=rax\n  %2:i32 = h_stctx r5, %0^\n  %3:i32 = h_stctx r6, %1^\n  %4 = h_exit #0\n", "holds %1" },
	//a kill that isn't the last use , a last use w/o one
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_stctx r5, %0^\n  %2:i32 = h_stctx r6, %0^\n  %3 = h_exit #0\n", "used later" },
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_stctx r5, %0\n  %2 = h_exit #0\n", "w/o a kill" },
	//a fill of a slot nothing was stored to , of another value's slot , out of the frame , a spill of a fill
	{ VH "  %0:i32 = h_fill #0 hr=rax\n  %1:i32 = h_stctx r5, %0^\n  %2 = h_exit #0\n", "holds nothing" },
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_ldctx r4 hr=rcx\n  %2:i32 = h_spill #0, %0^ fl=0x10\n  %3:i32 = h_fill #0 aux=0x20000001 fl=0x10 hr=rdx\n  %4:i32 = h_stctx r5, %3^\n  %5:i32 = h_stctx r6, %1^\n  %6 = h_exit #0\n", "doesn't hold %1" },
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_spill #1, %0^\n  %2 = h_exit #0\n", "out of the frame" },
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_spill #0, %0^\n  %2:i32 = h_fill #0 hr=rcx\n  %3:i32 = h_spill #0, %2^\n  %4 = h_exit #0\n", "spills a fill" },
	//a home refill after the home changed
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_ldctx r4 hr=rcx\n  %2:i32 = h_stctx r3, %1^\n  %3:i32 = h_ldctx r3 aux=0x20000000 fl=0x10 hr=rdx\n  %4:i32 = h_stctx r6, %3^\n  %5:i32 = h_stctx r7, %0^\n  %6 = h_exit #0\n", "written since" },
	//a home refill after a call (helpers may write guest state)
	{ VH "  %0:i32 = h_ldctx r3 hr=rbx\n  %1:i32 = x64_evcall hr=rax\n  %2:i32 = h_stctx r5, %1^\n  %3:i32 = h_ldctx r3 aux=0x20000000 fl=0x10 hr=rdx\n  %4:i32 = h_stctx r6, %3^\n  %5:i32 = h_stctx r7, %0^\n  %6 = h_exit #0\n", "written since" },
	//a copy that names another value
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_ldctx r4 hr=rcx\n  %2:i32 = h_copy %0^ aux=0x20000001 fl=0x10 hr=rdx\n  %3:i32 = h_stctx r6, %2^\n  %4:i32 = h_stctx r7, %1^\n  %5 = h_exit #0\n", "doesn't copy" },
	//a value across blocks
	{ "rgn @80003100 mtag=0x0000 props=0x182 host=x64\nb0 @80003100 succ=b1,-\n  %0:i32 = h_ldctx r3 hr=rax\n  %1 = h_br b1\nb1 @80003140 succ=-,-\n  %2:i32 = h_stctx r5, %0^\n  %3 = h_exit #0\n", "isn't defined" },
	//tied (h_validate) : the sum isn't in its first operand's register
	{ VH "  %0:i32 = h_ldctx r3 hr=rax\n  %1:i32 = h_ldctx r4 hr=rcx\n  %2:i32 = x64_add %0^, %1^ hr=rdx\n  %3:i32 = h_stctx r5, %2^\n  %4 = h_exit #0\n", "operand 0's register" },
};

static void t_vneg()
{
	for (u32 i = 0; i < sizeof(vnegs) / sizeof(vnegs[0]); i++)
	{
		nfn f;
		if (!parse(f, vnegs[i].txt))
		{
			CHECK(false);
			continue;
		}
		bool ok = ra_validate(f, kX64, err, sizeof(err));
		if (!vnegs[i].want)
		{
			if (!ok)
				printf("  case %u: %s\n", i, err);
			CHECK(ok);
		}
		else
		{
			if (ok || !strstr(err, vnegs[i].want))
				printf("  case %u: wanted '%s' , got %s\n", i, vnegs[i].want, ok ? "ok" : err);
			CHECK(!ok && strstr(err, vnegs[i].want));
		}
	}
}

//a refill of a load ra dropped (every use refilled , not in the text form) : checked against the slot where the
//load was (its aux : the node after it) , a store to the slot between is caught
static bool vdrop(u32 wslot)
{
	hb_begin(1);
	u16 ld = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	u16 l4 = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 4));
	u16 sc = H(OP_h_stctx, T_NONE, mk_slot(S_GPR + wslot), V(l4) | OV_KILL);
	u16 rf = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3), 0, 0, V(ld));
	u16 s5 = H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 5), V(rf) | OV_KILL);
	u16 ex = H(OP_h_exit, T_NONE, mk_imm(0));
	if (!hb_end())
		return true;
	//what ra leaves : the load dead , out of the block , its aux the node that followed it
	F.n[ld].fl |= NF_DEAD;
	F.aux[ld] = V(l4);
	F.n[rf].fl |= NF_RA;
	nb_begin(F);
	nb_at(F, 0);
	const u16 keep[] = { l4, sc, rf, s5, ex };
	for (u32 i = 0; i < 5; i++)
		nb_keep(F, keep[i]);
	nb_end(F);
	for (u32 i = 0; i < 5; i++)
		F.hreg[keep[i]][0] = F.hreg[keep[i]][1] = HR_NONE;
	F.hreg[l4][0] = mk_hr(X64C_G, X_RAX);
	F.hreg[rf][0] = mk_hr(X64C_G, X_RCX);
	F.props |= P_RA;
	bool ok = ra_validate(F, kX64, err, sizeof(err));
	if (!ok && !strstr(err, "written since"))
		printf("  vdrop r%u : %s\n", wslot, err);
	return ok;
}

//---- adversarial regions ----
static u64 st0[6];
static void st_mark()
{
	st0[0] = ra_st.spills;
	st0[1] = ra_st.fills;
	st0[2] = ra_st.remats;
	st0[3] = ra_st.homes;
	st0[4] = ra_st.copies;
	st0[5] = ra_st.drops;
}
#define D_SPILLS (ra_st.spills - st0[0])
#define D_FILLS (ra_st.fills - st0[1])
#define D_REMATS (ra_st.remats - st0[2])
#define D_HOMES (ra_st.homes - st0[3])
#define D_COPIES (ra_st.copies - st0[4])

//n loads , their pair sums kept until the end , then stored : computed values outlive the registers (stack slots)
static void t_pressure()
{
	const u32 N = 24;
	hb_begin(1);
	u16 ld[N], s[N];
	for (u32 i = 0; i < N; i++)
		ld[i] = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + i));
	for (u32 i = 0; i < N; i++)
		s[i] = H(OP_x64_add, T_I32, V(ld[i]), V(ld[(i + 1) % N]));
	for (u32 i = N; i-- > 0;)
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + i), V(s[i]));
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	st_mark();
	CHECK(ra_chk(F, kX64));
	CHECK(D_SPILLS > 0 && D_FILLS >= D_SPILLS && F.nspill > 0);
	//unmodified loads come back from their home , not a slot
	CHECK(D_HOMES > 0);
	//the values stored last (in reverse) are the first spilled : no more than N - 14 + a few
	CHECK(D_SPILLS <= N);
}

//constants used late come back as clones (no slot , no store)
static void t_remat()
{
	const u32 N = 20;
	hb_begin(1);
	u16 c[N], l[N];
	for (u32 i = 0; i < N; i++)
		c[i] = H(OP_h_const, T_I32, 0, 0, 0, 0x1000 + i);
	for (u32 i = 0; i < N; i++)
		l[i] = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + i));
	for (u32 i = 0; i < N; i++)
	{
		u16 a = H(OP_x64_add, T_I32, V(l[i]), V(c[i]));
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + i), V(a));
	}
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	st_mark();
	CHECK(ra_chk(F, kX64));
	CHECK(D_REMATS > 0 && D_SPILLS == 0);
	//the constants that were cloned everywhere are gone from the top
	CHECK(ra_st.drops > st0[5]);
}

//values live across a helper call : callee saved registers first , then the stack / homes ; xmms are all caller saved
static void t_calls()
{
	//three computed values across a call : rbx / rbp / r12-r14 , no spills
	hb_begin(1);
	u16 a = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	u16 b = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 4));
	u16 x = H(OP_x64_add, T_I32, V(a), V(b));
	u16 y = H(OP_x64_sub, T_I32, V(b), V(a));
	u16 z = H(OP_x64_xor, T_I32, V(x), V(y));
	u16 r = H(OP_x64_evcall, T_I32, V(a), V(b), mk_imm(5));
	u16 s = H(OP_x64_add, T_I32, V(x), V(r));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 5), V(s));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 6), V(y));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 7), V(z));
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	st_mark();
	CHECK(ra_chk(F, kX64));
	CHECK(D_SPILLS == 0 && D_FILLS == 0);
	if (D_SPILLS || D_FILLS)
		dump(F);
	u64 ce = kX64.bank[0].callee;
	CHECK((ce >> hr_reg(reg_of(F, x))) & 1);
	CHECK((ce >> hr_reg(reg_of(F, y))) & 1);
	CHECK((ce >> hr_reg(reg_of(F, z))) & 1);
	CHECK(reg_of(F, r) == mk_hr(X64C_G, X_RAX));

	//eight computed values and two f64s across a call : five fit , the rest and the f64s reload
	hb_begin(1);
	u16 v[8];
	u16 l0 = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 1));
	u16 f0 = H(OP_h_ldctx, T_F64, mk_slot(S_PS0 + 1));
	u16 f1 = H(OP_h_copy, T_F64, V(f0));
	for (u32 i = 0; i < 8; i++)
		v[i] = H(OP_x64_add, T_I32, V(l0), mk_imm((s32)i + 1));
	H(OP_x64_evcallv, T_NONE, V(l0), mk_imm(1));
	H(OP_h_interp, T_NONE, 0, 0, 0, 0x60000000);
	for (u32 i = 0; i < 8; i++)
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 8 + i), V(v[i]));
	H(OP_h_stctx, T_NONE, mk_slot(S_PS0 + 2), V(f0));
	H(OP_h_stctx, T_NONE, mk_slot(S_PS1 + 2), V(f1));
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	st_mark();
	CHECK(ra_chk(F, kX64));
	CHECK(D_SPILLS >= 3);
	//f0 refills from its home only up to the interp (it may write guest state) : f1 , a copy , needs a slot too
	CHECK(D_FILLS >= D_SPILLS);
}

//a guest slot's old value used after the slot is written (a store , a call that may write guest state) under
//pressure on the tiny host : it must not come back from its home . (a slip in ra's home tracking or ra_gwrite fails
//the validator here)
static void t_homes()
{
	for (u32 k = 0; k < 2; k++)
	{
		hb_begin(1, kTiny);
		u16 ld3 = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
		u16 ld4 = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 4));
		u16 x = H(OP_x64_add, T_I32, V(ld4), mk_imm(1));
		if (k == 0)
			H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 3), V(x));
		else
		{
			u16 r = H(OP_x64_evcall, T_I32, V(x), V(ld4), mk_imm(5));
			H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 9), V(r));
		}
		u16 p[8];
		for (u32 i = 0; i < 8; i++)
			p[i] = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 10 + i));
		u16 acc = p[0];
		for (u32 i = 1; i < 8; i++)
			acc = H(OP_x64_add, T_I32, V(p[i]), V(acc));
		for (u32 i = 0; i < 8; i++)
			H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 20 + i), V(p[i]));
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 5), V(ld3));
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 6), V(acc));
		H(OP_h_exit, T_NONE, mk_imm(0));
		CHECK(hb_end());
		CHECK(ra_chk(F, kTiny));
	}
}

//fixed and tied operands : the count in rcx while rcx holds a long lived value , a value in two fixed arguments ,
//arguments in each other's registers , a two address op whose first operand lives on
static void t_fixed()
{
	hb_begin(1);
	u16 a = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	u16 b = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 4));
	u16 c = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 5));
	u16 s1 = H(OP_x64_shl, T_I32, V(a), V(b));
	u16 s2 = H(OP_x64_shr, T_I32, V(b), V(c));//b : the count before , the shifted value now
	u16 s3 = H(OP_x64_sar, T_I32, V(c), V(c));
	u16 e1 = H(OP_x64_evcall, T_I32, V(a), V(a), V(b));
	u16 e2 = H(OP_x64_evcall, T_I32, V(e1), V(s1), V(s2));
	u16 e3 = H(OP_x64_evcall, T_I32, V(s2), V(e2), V(e1));
	u16 t = H(OP_x64_sub, T_I32, V(a), V(e3));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 6), V(t));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 7), V(a));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 8), V(s3));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 9), V(e3));
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	st_mark();
	CHECK(ra_chk(F, kX64));
	u32 rcx = mk_hr(X64C_G, X_RCX), rax = mk_hr(X64C_G, X_RAX);
	CHECK(opreg(F, s1, 1) == rcx && opreg(F, s2, 1) == rcx && opreg(F, s3, 1) == rcx);
	CHECK(opreg(F, e1, 0) == mk_hr(X64C_G, X_RDI) && opreg(F, e1, 1) == mk_hr(X64C_G, X_RSI) && opreg(F, e2, 2) == mk_hr(X64C_G, X_RDX));
	CHECK(reg_of(F, e3) == rax || count_op(F, OP_h_copy) > 0);
	//a lives on after the sub : the sub works on a copy
	CHECK(reg_of(F, t) != opreg(F, t, 1) && D_COPIES > 0);
}

//sync sites and exits mid block : a guest block head , the interpreter , an indirect exit , side exits through jcc
static void t_sites()
{
	hb_begin(3);
	u16 a = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	u16 b = H(OP_h_ldctx, T_I32, mk_slot(S_LR));
	u16 x = H(OP_x64_add, T_I32, V(a), V(b));
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 3), V(x));
	H(OP_h_gblk, T_NONE, 0, 0, 0, 0x80003108);
	H(OP_h_interp, T_NONE, 0, 0, 0, 0x7C0004AC);
	u16 y = H(OP_x64_or, T_I32, V(x), V(b));
	H(OP_x64_cmp, T_NONE, V(y), mk_imm(0));
	H(OP_x64_jcc, T_NONE, mk_imm(XC_NE), mk_blk(1), mk_blk(2));
	nb_at(F, 1);
	u16 c = H(OP_h_ldctx, T_I32, mk_slot(S_CTR));
	H(OP_h_exit_ind, T_NONE, V(c), mk_imm(EK_IND), 0, 0);
	nb_at(F, 2);
	u16 k = H(OP_h_const, T_I32, 0, 0, 0, 7);
	H(OP_x64_test, T_NONE, V(k), V(k));
	u16 s = H(OP_x64_setcc, T_I1, mk_imm(XC_E));
	H(OP_h_stctx, T_NONE, mk_slot(S_CA), V(s));
	H(OP_h_exit, T_NONE, mk_imm(EK_FIXED), 0, 0, 0x80003200);
	CHECK(hb_end());
	CHECK(ra_chk(F, kX64));
	//b lives across the interpreter call
	CHECK((kX64.bank[0].callee >> hr_reg(reg_of(F, b))) & 1);
}

//a weak use (a dirty value kept for a site's state map) : where it is , by the slot it is stored to next
static void t_smap()
{
	hb_begin(1);
	u16 a = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	u16 x = H(OP_x64_add, T_I32, V(a), mk_imm(4));
	H(OP_x64_evcallv, T_NONE, V(a), mk_imm(0), V(x) | OV_WEAK);
	H(OP_h_stctx, T_NONE, mk_slot(S_GPR + 4), V(x));
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	CHECK(ra_chk(F, kX64));
	u32 site = 0;
	for (u32 i = 0; i < F.nseq; i++)
		if (F.n[F.seq[i]].op == OP_x64_evcallv)
			site = F.seq[i];
	CHECK(site && F.smap[site] != NIR_NOSMAP);
	if (site && F.smap[site] != NIR_NOSMAP)
	{
		u32 p = F.smap[site];
		CHECK(F.pool[p] == 1);
		u64 e = F.pool[p + 1];
		CHECK(sm_slot(e) == S_GPR + 4 && sm_kind(e) == SMK_REG && sm_loc(e) == mk_hr(X64C_G, X_RDX));
	}
	//a weak value w/o a later store has no home : the region falls back
	hb_begin(1);
	a = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + 3));
	x = H(OP_x64_add, T_I32, V(a), mk_imm(4));
	H(OP_x64_evcallv, T_NONE, V(a), mk_imm(0), V(x) | OV_WEAK);
	H(OP_h_exit, T_NONE, mk_imm(0));
	CHECK(hb_end());
	CHECK(!ra_chk(F, kX64, true) && strstr(nir_fail_msg(F), "home"));
}

//---- random H regions ----
//own rng (NGC_RA_SEED) , fz_rnd for the guest words
static u32 rs = 0x5EED;
static u32 rnd(u32 n)
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs % n;
}
//a block of len rows over a pool of live values (gprs , some f64s) , exits / branches at the end . hot : values are
//picked from the oldest ones (long ranges , pressure)
static void gen_blk(u32 len, bool hot, u32 b, u32 nb)
{
	u16 gv[512], fv[64];
	u32 ng = 0, nf = 0;
	gv[ng++] = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + rnd(32)));
	for (u32 i = 0; i < len && ng < 500 && nf < 60; i++)
	{
		u32 r = rnd(103);
		u32 pa = hot && rnd(2) ? rnd(ng < 4 ? ng : 4) : rnd(ng);
		u32 pb = rnd(ng);
		opnd va = V(gv[pa]), vb = rnd(5) ? V(gv[pb]) : mk_imm((s32)rnd(64));
		if (r < 14)
			gv[ng++] = H(OP_h_ldctx, T_I32, mk_slot(S_GPR + rnd(32)));
		else if (r < 22)
			gv[ng++] = H(OP_h_const, T_I32, 0, 0, 0, rnd(4) ? rnd(8) : rnd(0x7FFFFFFF));
		else if (r < 42)
		{
			static const u16 al[] = { OP_x64_add, OP_x64_sub, OP_x64_and, OP_x64_or, OP_x64_xor };
			gv[ng++] = H(al[rnd(5)], T_I32, va, vb);
		}
		else if (r < 46)
			gv[ng++] = H(rnd(2) ? OP_x64_neg : OP_x64_not, T_I32, va);
		else if (r < 52)
		{
			static const u16 sh[] = { OP_x64_shl, OP_x64_shr, OP_x64_sar };
			gv[ng++] = H(sh[rnd(3)], T_I32, va, rnd(3) ? vb : mk_imm((s32)rnd(32)));
		}
		else if (r < 56)
		{
			H(rnd(2) ? OP_x64_cmp : OP_x64_test, T_NONE, va, vb);
			u16 c = H(OP_x64_setcc, T_I1, mk_imm((s32)rnd(16)));
			H(OP_h_stctx, T_NONE, mk_slot(S_CA), V(c));
		}
		else if (r < 62)
		{
			opnd c = rnd(3) ? V(gv[rnd(ng)]) : 0;
			if (rnd(3))
				gv[ng++] = H(OP_x64_evcall, T_I32, va, vb, c);
			else
				H(OP_x64_evcallv, T_NONE, va, c, vb);
		}
		else if (r < 64)
			H(OP_h_interp, T_NONE, 0, 0, 0, 0x60000000);
		else if (r < 66)
			H(OP_h_gblk, T_NONE, 0, 0, 0, 0x80003100 + 4 * i);
		else if (r < 76)
			H(OP_h_stctx, T_NONE, mk_slot(S_GPR + rnd(32)), rnd(8) ? va : mk_imm(3));
		else if (r < 80)
			gv[ng++] = H(OP_h_copy, T_I32, va);
		else if (r < 86)
			fv[nf++] = H(OP_h_ldctx, T_F64, mk_slot(S_PS0 + rnd(32)));
		else if (r < 90 && nf)
		{
			u16 c = H(OP_h_copy, T_F64, V(fv[rnd(nf)]));
			fv[nf++] = c;
		}
		else if (r < 94 && nf)
			H(OP_h_stctx, T_NONE, mk_slot(S_PS1 + rnd(32)), V(fv[hot ? rnd(nf < 2 ? nf : 2) : rnd(nf)]));
		else if (r < 97)
			H(OP_h_stctx, T_NONE, mk_slot(S_SYN0 + rnd(8)), va);
		else if (r < 98)
			gv[ng++] = H(OP_h_ldctx, T_I32, mk_slot(S_SYN0 + rnd(8)));
		else
		{
			//the other x64 rows : fixed pairs (mul / div) , clobbers , three operand ones , flag readers
			u32 k = rnd(12);
			if (k == 0)
				gv[ng++] = H(OP_x64_imul, T_I32, va, vb);
			else if (k == 1)
				gv[ng++] = H(rnd(2) ? OP_x64_mulhs : OP_x64_mulhu, T_I32, va, V(gv[pb]));
			else if (k == 2)
				gv[ng++] = H(rnd(2) ? OP_x64_divs : OP_x64_divu, T_I32, va, V(gv[pb]));
			else if (k == 3)
				gv[ng++] = H(OP_x64_lea, T_I32, va, rnd(2) ? V(gv[pb]) : 0, 0, rnd(64) << 2);
			else if (k == 4)
				gv[ng++] = H(rnd(2) ? OP_x64_clz : OP_x64_sx8, T_I32, va);
			else if (k == 5)
				gv[ng++] = H(OP_x64_imulo, T_I32, va, V(gv[pb]));
			else if (k == 6)
			{
				H(OP_x64_cmp, T_NONE, va, vb);
				u16 c = H(OP_x64_cmov, T_I32, mk_imm((s32)rnd(16)), V(gv[rnd(ng)]), V(gv[pb]));
				gv[ng++] = c;
			}
			else if (k == 7)
			{
				H(OP_x64_bt, T_NONE, va, mk_imm((s32)rnd(32)));
				gv[ng++] = H(OP_x64_adc, T_I32, V(gv[pb]), vb);
			}
			else if (k == 8)
				gv[ng++] = H(OP_x64_ldm, T_I32, 0, 0, 0, 0x100 + 4 * rnd(8));
			else if (k == 9)
				H(OP_x64_stm, T_I32, va, 0, 0, 0x100 + 4 * rnd(8));
			else if (k == 10)
			{
				H(OP_x64_test, T_NONE, va, va);
				H(OP_x64_setm, T_NONE, mk_imm((s32)rnd(16)), 0, 0, 0x200 + rnd(32));
			}
			else
			{
				H(OP_x64_cmp, T_NONE, va, vb);
				u16 c = H(OP_x64_setcc, T_I32, mk_imm((s32)rnd(16)), V(gv[rnd(ng)]));
				gv[ng++] = c;
			}
		}
	}
	//keep some values alive to the end
	for (u32 i = 0; i < 4 && ng; i++)
		H(OP_h_stctx, T_NONE, mk_slot(S_GPR + rnd(32)), V(gv[rnd(ng)]));
	for (u32 i = 0; i < 2 && nf; i++)
		H(OP_h_stctx, T_NONE, mk_slot(S_PS0 + rnd(32)), V(fv[rnd(nf)]));
	u32 t = rnd(4);
	if (b + 2 < nb && t < 2)
	{
		H(OP_x64_cmp, T_NONE, V(gv[rnd(ng)]), V(gv[rnd(ng)]));
		H(OP_x64_jcc, T_NONE, mk_imm((s32)rnd(16)), mk_blk(b + 1), mk_blk(b + 2));
	}
	else if (b + 1 < nb && t < 3)
		H(OP_h_br, T_NONE, mk_blk(b + 1));
	else if (t == 3)
		H(OP_h_exit_ind, T_NONE, V(gv[rnd(ng)]), mk_imm(EK_IND));
	else
		H(OP_h_exit, T_NONE, mk_imm(0), 0, 0, 0x80004000);
}

static u32 rand_regions(const hdesc& d, u32 iters, u32 maxlen)
{
	u32 bad = 0, nfail = 0;
	for (u32 it = 0; it < iters; it++)
	{
		u32 nb = 1 + rnd(4);
		hb_begin(nb, d);
		bool hot = rnd(2);
		for (u32 b = 0; b < nb; b++)
		{
			nb_at(F, (u16)b);
			gen_blk(1 + rnd(maxlen), hot, b, nb);
		}
		if (!hb_end())
		{
			bad++;
			continue;
		}
		if (!ra_chk(F, d, true))
		{
			//out of spill slots is an honest fallback , anything else a bug
			if (!F.fail || !strstr(nir_fail_msg(F), "spill slots"))
			{
				if (F.fail)
				{
					printf("  ra: %s\n", nir_fail_msg(F));
					nb_begin(F);
					nb_end(F);
				}
				if (++bad <= 2)
					printf("  (it %u on %s)\n", it, d.name);
			}
			else
				nfail++;
		}
	}
	printf("  %u random regions on %s : %u bad , %u out of slots\n", iters, d.name, bad, nfail);
	return bad;
}

static void t_random()
{
	const char* s = getenv("NGC_RA_SEED");
	rs = s ? (u32)strtoul(s, 0, 0) | 1 : 0x5EED;
	u32 n = getenv("NGC_RA_ITERS") ? (u32)strtoul(getenv("NGC_RA_ITERS"), 0, 0) : 1500;
	printf("  seed 0x%X\n", rs);
	CHECK(rand_regions(kX64, n, 120) == 0);
	CHECK(rand_regions(kTiny, n, 60) == 0);
}

//---- select's output of random guest programs (loops , several blocks , out of ssa) ----
//up to select (validated after every pass) , then ra here (timed , checked like the rest)
static const jit_pass* const pipe_ra[] = { &P_gdead, &P_lift, &P_ctrack, &P_dce, &P_ossa, &P_x64_legal, &P_x64_sel };
static const jit_profile kRaFull = { "ra_full", 255, 16, true, true, false, false, 0, pipe_ra, (u8)(sizeof(pipe_ra) / sizeof(pipe_ra[0])) };
static const jit_profile kRaLight = { "ra_light", GISA_BLK_CAP, 1, false, false, false, false, 0, pipe_ra, (u8)(sizeof(pipe_ra) / sizeof(pipe_ra[0])) };

static u16 gpool[1024];
static u32 ngpool;
static u32 gen_op()
{
	for (u32 t = 0; t < 64; t++)
	{
		u32 g = gpool[rnd(ngpool)];
		u32 w = fz_word(g);
		const gisa::op_desc& d = gisa::desc(g);
		for (u32 i = 0; i < d.nopr && w; i++)
		{
			u32 k = d.opr[i].kind;
			if (k == gisa::K_rD || k == gisa::K_rS || k == gisa::K_rA || k == gisa::K_rB)
			{
				u32 m = 31u << d.opr[i].lo;
				w = (w & ~m) | ((rnd(10) << d.opr[i].lo) & m);
			}
		}
		if (w && gisa::decode(w) == g)
			return w;
	}
	return 0x60000000;
}
static u32 bc_w(u32 bo, u32 bi, s32 disp)
{
	return 0x40000000 | (bo << 21) | (bi << 16) | ((u32)disp & 0xFFFC);
}

static void t_progs()
{
	ngpool = 0;
	for (u32 g = 0; g < gisa::GOP_COUNT && ngpool < 1024; g++)
		if (fz_safe(g) && !(gisa::desc(g).flags & gisa::F_ENDBLK))
			gpool[ngpool++] = (u16)g;
	CHECK(ngpool > 50);
	const u32 PC = 0x80005000;
	static u32 w[256];
	u32 ok = 0, nfail = 0, sel = 0, other = 0;
	u64 us = 0;
	u64 s0 = ra_st.spills, f0 = ra_st.fills, r0 = ra_st.remats, h0 = ra_st.homes, n0 = ra_st.nodes;
	jit_dbg o = jit_debug;
	jit_debug.validate = true;
	for (u32 it = 0; it < 600; it++)
	{
		u32 nb = 2 + rnd(6), n = 0, start[8];
		u32 len[8];
		for (u32 b = 0; b < nb; b++)
		{
			len[b] = 2 + rnd(14);
			start[b] = n;
			n += len[b] + 1;
		}
		for (u32 b = 0; b < nb; b++)
		{
			for (u32 i = 0; i < len[b]; i++)
				w[start[b] + i] = gen_op();
			u32 at = start[b] + len[b];
			s32 here = (s32)at * 4;
			u32 r = rnd(8);
			u32 tb = rnd(nb);
			if (r < 3)
				w[at] = bc_w(16, 0, (s32)start[rnd(b + 1)] * 4 - here);//bdnz back
			else if (r < 6 && tb > b)
				w[at] = bc_w(rnd(2) ? 12 : 4, rnd(32), (s32)start[tb] * 4 - here);
			else if (r < 7)
				w[at] = 0x4E800020;
			else
				w[at] = gen_op();
		}
		w[n++] = 0x48000000;
		for (u32 i = 0; i < n; i++)
			g_w32((PC & 0x01FFFFFF) + i * 4, w[i]);
		nfn& f = F;
		f.ar = ar;
		const jit_profile& p = it & 1 ? kRaLight : kRaFull;
		rgn_form(f, PC, p, 0);
		f.hd = &kX64;
		bool r_ok = !f.oflow && pm_run(f, p, err, sizeof(err));
		if (r_ok)
		{
			jit_debug = o;
			snap(f);
			u64 t0 = plat_time_us();
			r_ok = ra_run(f, kX64);
			us += plat_time_us() - t0;
			jit_debug.validate = true;
			if (!r_ok)
				snprintf(err, sizeof(err), "%s", nir_fail_msg(f));
			else
			{
				//ra_chk's checks on this run
				cfg_build(f);
				bool v = nir_validate(f, err, sizeof(err)) && ra_validate(f, kX64, err, sizeof(err)) && orig_ok(f, err, sizeof(err));
				if (!v)
				{
					r_ok = false;
					memmove(err + 4, err, sizeof(err) - 4);
					memcpy(err, "ra: ", 4);
					err[sizeof(err) - 1] = 0;
				}
			}
		}
		if (r_ok)
			ok++;
		else if (strncmp(err, "x64_sel", 7) == 0 || strncmp(err, "x64_legal", 9) == 0)
			sel++;
		else if (strstr(err, "spill slots"))
			nfail++;
		else
		{
			if (++other <= 3)
			{
				printf("  prog %u (%s): %s\n", it, p.name, err);
				dump(f);
			}
		}
	}
	jit_debug = o;
	printf("  %u programs : %u allocated (validated) , %u stop in select , %u out of slots , %u ra problems\n", 600u, ok, sel, nfail, other);
	u64 nn = ra_st.nodes - n0;
	printf("  ra stats : nodes %llu spills %llu fills %llu remats %llu homes %llu , %llu us (%.1f ns / node)\n", (unsigned long long)nn, (unsigned long long)(ra_st.spills - s0), (unsigned long long)(ra_st.fills - f0), (unsigned long long)(ra_st.remats - r0), (unsigned long long)(ra_st.homes - h0), (unsigned long long)us, nn ? 1000.0 * us / nn : 0.0);
	CHECK(other == 0);
	CHECK(ok > 0);
}

//---- the code ra allocated , run (x86-64 hosts : jit_fuzz.h c.jit , the interpreter the reference) : long int /
//load-store sequences , up to a whole guest block (64 insns , r0-r26 live : pressure , calls , homes) , validated ----
static void t_exec()
{
#if NGC_JIT_HOST
	if (!rt_init())
	{
		printf("  run : no runtime , skipped\n");
		return;
	}
	fz_cfg c;
	fz_default(c);
	c.nprof = 0;
	c.jit = true;
	c.verbose = 0;
	c.iters = getenv("NGC_RA_ITERS") ? (u32)strtoul(getenv("NGC_RA_ITERS"), 0, 0) / 20 : 60;
	static u32 ops[gisa::GOP_COUNT];
	u32 n = 0;
	for (u32 g = 0; g < gisa::GOP_COUNT; g++)
	{
		const gisa::op_desc& d = gisa::desc(g);
		if (fz_safe(g) && !(d.flags & (gisa::F_FPU | gisa::F_PS | gisa::F_PRIV | gisa::F_SPR | gisa::F_BRANCH | gisa::F_TRAP)))
			ops[n++] = g;
	}
	jit_dbg o = jit_debug;
	jit_debug.validate = true;
	u64 r0 = fz_jit_runs, s0 = ra_st.spills, f0 = ra_st.fills, h0 = ra_st.homes;
	u32 bad = 0;
	for (u32 len = 16; len <= 64; len *= 2)
		bad += fz_seq(ops, n, len, c);
	jit_debug = o;
	printf("  run : %llu jit runs , %u mismatches , spills %llu fills %llu homes %llu\n", (unsigned long long)(fz_jit_runs - r0), bad, (unsigned long long)(ra_st.spills - s0), (unsigned long long)(ra_st.fills - f0), (unsigned long long)(ra_st.homes - h0));
	CHECK(bad == 0);
	CHECK(fz_jit_runs > r0);
	rt_term();
	gc_reset(0x80003100);
#endif
}

static int t_ra()
{
	fails = 0;
	if (!ar)
		ar = nir_arena_new();
	if (!pre)
		pre = (presnap*)malloc(sizeof(presnap));
	t_contract();
	t_vneg();
	CHECK(vdrop(6) && !vdrop(3));
	t_pressure();
	t_homes();
	t_remat();
	t_calls();
	t_fixed();
	t_sites();
	t_smap();
	t_random();
	t_progs();
	t_exec();
	printf("  ra : regions %llu blocks %llu spills %llu fills %llu remats %llu homes %llu copies %llu drops %llu , max live gpr %u xmm %u\n", (unsigned long long)ra_st.regions, (unsigned long long)ra_st.blocks, (unsigned long long)ra_st.spills, (unsigned long long)ra_st.fills, (unsigned long long)ra_st.remats, (unsigned long long)ra_st.homes, (unsigned long long)ra_st.copies, (unsigned long long)ra_st.drops, ra_st.maxpress[0], ra_st.maxpress[1]);
	return fails;
}
UNIT_TEST(jit_ra, t_ra);
