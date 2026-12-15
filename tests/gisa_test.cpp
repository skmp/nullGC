//gisa (gc/gekko/gisa*.h) : parity w/ the ovh tables (ids , masks , keys , decode) , the startup tree build ,
//fields , def/use , block ends , vclass
#include "unit.h"
#include "gc/gekko/gisa_cx.h"
//the ovh tables , ovh::GOP_* / ovh::gekko_decode
namespace ovh
{
#include "gc/gekko/gekko_decode.inc"
}

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

//---- ovh parity , at compile time ----
struct ovh_row
{
	u32 mask, key;
	const char* name;
};
static constexpr ovh_row ovh_rows[] = {
#define GEKKO_OP(n, d, p, m, k) { m, k, d },
#include "gc/gekko/gekko_ops.inc"
#undef GEKKO_OP
};
constexpr u32 cx_len(const char* s)
{
	u32 n = 0;
	while (s[n])
		n++;
	return n;
}
//ovh names the Rc/OE/LK forms w/ an x (addx) , gisa by the mnemonic (add)
constexpr bool name_eq(const char* o, const char* g)
{
	u32 no = cx_len(o), ng = cx_len(g);
	if (no == ng + 1 && o[ng] == 'x')
		no = ng;
	return gisa::sv(o, no).eq(gisa::sv(g, ng));
}
constexpr bool ovh_parity()
{
	if (sizeof(ovh_rows) / sizeof(ovh_rows[0]) != gisa::GOP_COUNT || (u32)ovh::GOP_COUNT != (u32)gisa::GOP_COUNT)
		return false;
	for (u32 i = 0; i < gisa::GOP_COUNT; i++)
	{
		if (ovh_rows[i].mask != gisa::cx_tab.o[i].mask || ovh_rows[i].key != gisa::cx_tab.o[i].key)
			return false;
		if (!name_eq(ovh_rows[i].name, gisa::cx_tab.o[i].name))
			return false;
	}
	return true;
}
static_assert(ovh_parity(), "gisa_ops.def and ovh/gekko_ops.txt differ (order , masks , keys or names)");
static_assert(ovh::GOP_addx == (u32)gisa::GOP_addx && ovh::GOP_psq_stu == (u32)gisa::GOP_psq_stu, "ids");

//typed fields
static_assert(gisa::fld<gisa::GOP_addi, gisa::K_SIMM>(0x3861fff0) == (u32)-16, "addi simm");
static_assert(gisa::fld<gisa::GOP_addi, gisa::K_rD>(0x3861fff0) == 3, "addi rD");
static_assert(gisa::fld<gisa::GOP_addi, gisa::K_rA0>(0x3861fff0) == 1, "addi rA0");
static_assert(gisa::fld<gisa::GOP_bx, gisa::K_LI>(0x4bfffffc) == (u32)-1, "b -4 (words)");
static_assert(gisa::fld<gisa::GOP_psq_l, gisa::K_d12>(0xe0230ffc) == (u32)-4, "psq_l d12");
static_assert(gisa::fld<gisa::GOP_rlwinmx, gisa::K_ME>(0x5463063e) == 31, "rlwinm me");

static u32 rng_s = 0x67697361;
static u32 rng()
{
	u32 x = rng_s;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return rng_s = x;
}

static void t_decode()
{
	using namespace gisa;
	CHECK(GOP_COUNT == 222);
	u32 bad = 0;
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		const op_desc& o = desc(i);
		bad += decode(o.key) != i;
		bad += decode(o.key | ~o.mask) != i;
		//random open bits
		for (u32 k = 0; k < 256; k++)
		{
			u32 w = o.key | (rng() & ~o.mask);
			bad += decode(w) != i || ovh::gekko_decode(w) != i;
		}
	}
	CHECK(bad == 0);
	//random words , ovh vs gisa (exhaustive 2^32 was run once , see the P0 notes in docs/dynarec/DESIGN.md)
	bad = 0;
	for (u32 k = 0; k < 2000000; k++)
	{
		u32 w = rng();
		bad += decode(w) != ovh::gekko_decode(w);
		//every primary , random rest
		w = (w & 0x03FFFFFF) | ((k & 63) << 26);
		bad += decode(w) != ovh::gekko_decode(w);
	}
	CHECK(bad == 0);
	CHECK(decode(0x7c2004ac) == GOP_sync && decode(0x7c4004ac) == GOP_sync);
	CHECK(decode(0) == GOP_INVALID && decode(0xFFFFFFFF) == ovh::gekko_decode(0xFFFFFFFF));
	CHECK(dt.nlut <= GISA_MAXL && dt.nnode <= GISA_MAXN);
}

//the startup build (GISA_RT_TREE , gcc < 10) gives the same tables as the compiler , on every host
static gisa::dtree_big rt_big;
static gisa::dtables rt_dt;
static volatile u32 rt_maxbits = GISA_TREE_MAXBITS;
static void t_rt_tree()
{
	using namespace gisa;
	rt_big = build_tree(cx_tab, GOP_COUNT, rt_maxbits, GISA_TREE_REPL);
	rt_dt = pack_tree(rt_big, cx_tab);
	CHECK(cx_self_check(rt_dt));
	CHECK(rt_dt.root == dt.root && rt_dt.nlut == dt.nlut && rt_dt.nnode == dt.nnode);
	CHECK(memcmp(rt_dt.lut, dt.lut, sizeof(dt.lut)) == 0 && memcmp(rt_dt.l1, dt.l1, sizeof(dt.l1)) == 0);
	CHECK(memcmp(rt_dt.node, dt.node, sizeof(dt.node)) == 0);
	CHECK(memcmp(rt_dt.mk, dt.mk, sizeof(dt.mk)) == 0);
}

static void t_fields()
{
	using namespace gisa;
	//the interpreter's field macros (cpu_ops_common.h) , for every op that has the field
	u32 bad = 0;
	for (u32 i = 0; i < GOP_COUNT; i++)
	{
		for (u32 k = 0; k < 64; k++)
		{
			u32 w = desc(i).key | (rng() & ~desc(i).mask);
			if (has(i, K_rD))
				bad += field(i, K_rD, w) != ((w >> 21) & 31);
			if (has(i, K_rA))
				bad += field(i, K_rA, w) != ((w >> 16) & 31);
			if (has(i, K_rB))
				bad += field(i, K_rB, w) != ((w >> 11) & 31);
			if (has(i, K_fC))
				bad += field(i, K_fC, w) != ((w >> 6) & 31);
			if (has(i, K_SIMM))
				bad += field(i, K_SIMM, w) != (u32)(s32)(s16)w;
			if (has(i, K_crfD))
				bad += field(i, K_crfD, w) != ((w >> 23) & 7);
			if (has(i, K_Rc))
				bad += field(i, K_Rc, w) != (w & 1);
			if (has(i, K_OE))
				bad += field(i, K_OE, w) != ((w >> 10) & 1);
		}
	}
	CHECK(bad == 0);
	CHECK(spr_num(0x7c6802a6) == 8);//mflr r3
	CHECK(spr_num(0x7c7ae3a6) == 922);//mtspr dmau
	CHECK(!has(GOP_addx, K_SIMM) && has(GOP_addx, K_OE) && field(GOP_addx, K_SIMM, 0x7c632214) == 0);

	//derived columns
	CHECK(desc(GOP_lwzu).mem & MF_UPD);
	CHECK((desc(GOP_lwzx).mem & (MF_X | MF_UPD)) == MF_X);
	CHECK((desc(GOP_lwz).mem & (MF_X | MF_UPD | MF_SIZE)) == 4);
	CHECK((desc(GOP_lha).mem & (MF_SX | MF_SIZE)) == (MF_SX | 2));
	CHECK(desc(GOP_stwbrx).mem & MF_BR);
	CHECK(desc(GOP_addx).flags & F_RC && desc(GOP_addx).flags & F_OE && !(desc(GOP_addi).flags & F_RC));
	CHECK(desc(GOP_bx).flags & F_LKF);
	CHECK(desc(GOP_sc).trap == TR_SC);
	CHECK(desc(GOP_lwz).trap == 0 && desc(GOP_lmw).trap == TR_ALIGN);
	CHECK(desc(GOP_faddx).trap == (TR_FPU | TR_FPE) && (desc(GOP_mtmsr).trap & (TR_PRIV | TR_FPE)) == (TR_PRIV | TR_FPE));
	CHECK(desc(GOP_ps_add).trap & TR_PROG);
	CHECK(desc(GOP_INVALID).mask == 0 && desc(GOP_INVALID).key == 1);
}

static void t_ud()
{
	using namespace gisa;
	//stwux r5,r6,r7
	defuse u = ud(GOP_stwux, 0x7ca6396e);
	CHECK(u.use.gprs == ((1u << 5) | (1u << 6) | (1u << 7)) && u.def.gprs == (1u << 6) && (u.def.xs & XS_MEM));
	//addeo. r3,r4,r5
	u = ud(GOP_addex, 0x7c642d15);
	CHECK(u.use.gprs == ((1u << 4) | (1u << 5)) && u.def.gprs == (1u << 3));
	CHECK((u.use.xs & (XS_CA | XS_SO)) == (XS_CA | XS_SO) && (u.def.xs & (XS_CA | XS_OV | XS_SO)) == (XS_CA | XS_OV | XS_SO));
	CHECK(u.def.crbits == 0xF0000000);
	//add r3,r4,r5 : nothing implicit
	u = ud(GOP_addx, 0x7c642a14);
	CHECK(u.use.gprs == ((1u << 4) | (1u << 5)) && u.def.gprs == (1u << 3) && !u.use.xs && !u.def.xs && !u.def.crbits);
	//lwz r3,8(0) : ra0=0 reads no register
	u = ud(GOP_lwz, 0x80600008);
	CHECK(u.use.gprs == 0 && u.def.gprs == (1u << 3) && (u.use.xs & XS_MEM));
	//bdnz : ctr , no cr bit
	u = ud(GOP_bcx, 0x4200fff8);
	CHECK((u.use.xs & XS_CTR) && (u.def.xs & XS_CTR) && u.use.crbits == 0 && (u.def.xs & XS_PC));
	//bne cr1 (bo 4 , bi 6)
	u = ud(GOP_bcx, 0x40860010);
	CHECK(!(u.use.xs & XS_CTR) && u.use.crbits == (0x80000000u >> 6));
	//blrl
	u = ud(GOP_bclrx, 0x4e800021);
	CHECK((u.use.xs & XS_LR) && (u.def.xs & XS_LR) && !u.use.crbits);
	//lmw r29,0(r1)
	u = ud(GOP_lmw, 0xbba10000);
	CHECK(u.def.gprs == 0xE0000000 && u.use.gprs == 2);
	//lswi r30,r3,12 : r30 r31 r0
	u = ud(GOP_lswi, 0x7fc3644a);
	CHECK(u.def.gprs == 0xC0000001);
	//mtcrf 0x81,r3
	u = ud(GOP_mtcrf, 0x7c681120);
	CHECK(u.def.crbits == 0xF000000F && u.use.gprs == 8);
	//mflr r3 , mtspr gqr2 , mftb
	u = ud(GOP_mfspr, 0x7c6802a6);
	CHECK(u.use.xs == XS_LR && u.def.gprs == 8);
	u = ud(GOP_mtspr, 0x7c72e3a6);
	CHECK((u.def.xs & (XS_GQR0 << 2)) && (u.use.xs & XS_MSR) && u.use.gprs == 8);
	CHECK(ud(GOP_mftb, 0x7c6c42e6).use.xs == XS_TB);
	//fadds. f1,f2,f3 : cr1 , fpscr
	u = ud(GOP_faddsx, 0xec22182b);
	CHECK(u.use.fps0 == 0xC && !u.use.fps1 && u.def.fps0 == 2 && u.def.fps1 == 2 && u.fpx0 && u.def.crbits == 0x0F000000 && (u.use.xs & XS_FPSCR) && (u.use.xs & XS_MSR));
	//cmpw cr7,r3,r4 : so
	u = ud(GOP_cmp, 0x7f832000);
	CHECK(u.def.crbits == 0xF && (u.use.xs & XS_SO) && u.use.gprs == 0x18);
	//crxor 6,6,6
	u = ud(GOP_crxor, 0x4cc63182);
	CHECK(u.use.crbits == (0x80000000u >> 6) && u.def.crbits == (0x80000000u >> 6));
	//psq_l f1,0(r3),0,2 : gqr2
	u = ud(GOP_psq_l, 0xe0232000);
	CHECK((u.use.xs & (XS_GQR0 << 2)) && (u.use.xs & XS_HID2) && u.def.fps0 == 2 && u.def.fps1 == 2);
	//lfd f7,0(r3) : ps0 only (ps1 kept) , fadd f1,f2,f3 too , fmuls/ps_add both lanes
	u = ud(GOP_lfd, 0xc8e30000);
	CHECK(u.def.fps0 == 0x80 && u.def.fps1 == 0 && !u.fpx0);
	u = ud(GOP_faddx, 0xfc22182a);
	CHECK(u.def.fps0 == 2 && u.def.fps1 == 0 && u.use.fps1 == 0 && u.fpx0);
	u = ud(GOP_ps_add, 0x1022182a);
	CHECK(u.def.fps1 == 2 && u.use.fps1 == 0xC);
	//mtsrr0 r3 : srr0 alone , mtsprg0 r3 : the shared spr slot is kept in part
	u = ud(GOP_mtspr, 0x7c7a03a6);
	CHECK(u.def.xs == XS_SRR0 && !(u.use.xs & XS_SRR));
	u = ud(GOP_mtspr, 0x7c7043a6);
	CHECK((u.def.xs & XS_SPR) && (u.use.xs & XS_SPR));
	//lswx : may def , every gpr in use too . stores keep the rest of memory
	u = ud(GOP_lswx, 0x7c64142a);
	CHECK(u.def.gprs == 0xFFFFFFFF && u.use.gprs == 0xFFFFFFFF);
	CHECK(ud(GOP_stw, 0x90610008).use.xs & XS_MEM);
	//mtfsb1 31 , stwcx.
	CHECK(ud(GOP_mtfsb1x, 0xffe0004c).def.xs & XS_FPSCR);
	u = ud(GOP_stwcx_dot, 0x7c60212d);
	CHECK((u.use.xs & XS_RESV) && (u.def.xs & XS_RESV) && u.def.crbits == 0xF0000000);
}

static void t_blocks()
{
	using namespace gisa;
	CHECK(ends_block(GOP_bx, 0x48000010) && ends_block(GOP_bcx, 0x4082fff0) && ends_block(GOP_bclrx, 0x4e800020));
	CHECK(ends_block(GOP_bcctrx, 0x4e800420) && ends_block(GOP_sc, 0x44000002) && ends_block(GOP_rfi, 0x4c000064));
	CHECK(ends_block(GOP_isync, 0x4c00012c) && ends_block(GOP_mtmsr, 0x7c600124) && ends_block(GOP_icbi, 0x7c001fac));
	CHECK(ends_block(GOP_mtfsfx, 0xfdfe058e));
	//mtspr : hid0 , gqr , dec end it , lr/ctr don't
	CHECK(ends_block(GOP_mtspr, 0x7c70fba6) && ends_block(GOP_mtspr, 0x7c72e3a6) && ends_block(GOP_mtspr, 0x7c7603a6));
	CHECK(!ends_block(GOP_mtspr, 0x7c6803a6) && !ends_block(GOP_mtspr, 0x7c6903a6));
	CHECK(!ends_block(GOP_addx, 0x7c642a14) && !ends_block(GOP_tw, 0x7fe00008) && !ends_block(GOP_lwz, 0x80600008));
	CHECK(time_obs(GOP_mftb, 0x7c6c42e6) && time_obs(GOP_mfspr, 0x7c7602a6) && !time_obs(GOP_mfspr, 0x7c6802a6));
	//vclass
	CHECK(vclass(GOP_addx, 0x7c642a14) == V_COPY && vclass(GOP_addx, 0x7c642a15) == V_RCFIX);
	CHECK(vclass(GOP_addx, 0x7c642e14) == V_OVFIX && vclass(GOP_andi_dot, 0x70630001) == V_RCFIX);
	CHECK(vclass(GOP_cmp, 0x7f832000) == V_COPY && vclass(GOP_cmp, 0x7fa32000) == V_LOWER);
	CHECK(vclass(GOP_addcx, 0x7c642814) == V_CAFIX && vclass(GOP_lwz, 0x80600008) == V_MEM);
	CHECK(vclass(GOP_faddx, 0xfc22182a) == V_COPY && vclass(GOP_faddx, 0xfc22182b) == V_LOWER);
	CHECK(vclass(GOP_divwx, 0x7c641bd6) == V_LOWER && vclass(GOP_INVALID, 0) == V_LOWER);
}

static int gisa_tests()
{
	fails = 0;
	t_decode();
	t_rt_tree();
	t_fields();
	t_ud();
	t_blocks();
	return fails;
}
UNIT_TEST(gisa, gisa_tests);
