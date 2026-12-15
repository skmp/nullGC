//gisa::ud() against the interpreter handlers : random words of every op , random state .
//def : everything the op changed is in def . use : a slot outside use is perturbed , the op rerun , every def
//slot must come out the same (def is a must def , partial writers list the slot in use too , see gisa.h)
#include "unit.h"
#include "gc/gc.h"
#include "gc/gekko/cpu_ops_common.h"
#include "gc/gekko/mtag.h"
#include "gc/gekko/gisa.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

using namespace gisa;

static u32 ud_rs = 0x75646675;
static u32 rng()
{
	u32 x = ud_rs;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return ud_rs = x;
}
static u64 rng64()
{
	u64 h = rng();
	return (h << 32) | rng();
}

//slots : 0-31 gpr , 32-63 ps0 , 64-95 ps1 , 96-127 cr bit , then the xs ones
enum
{
	E_PS0 = 32,
	E_PS1 = 64,
	E_CR = 96,
	E_SO = 128,
	E_OV,
	E_CA,
	E_BC,
	E_LR,
	E_CTR,
	E_FPSCR,
	E_SRR0,
	E_SRR1,
	E_GQR,
	E_HID2 = E_GQR + 8,
	E_PC,
	E_RESV,
	E_COUNT
};
struct st
{
	u32 v[E_COUNT][2];
};
static u64 rd_lane(u32 r, u32 l)
{
	u64 v;
	memcpy(&v, l ? &fpr[r].ps1 : &fpr[r].ps0, 8);
	return v;
}
static void wr_lane(u32 r, u32 l, u64 v)
{
	memcpy(l ? &fpr[r].ps1 : &fpr[r].ps0, &v, 8);
}
static void save(st& s)
{
	memset(&s, 0, sizeof(s));
	for (u32 i = 0; i < 32; i++)
	{
		s.v[i][0] = gpr[i];
		u64 a = rd_lane(i, 0), b = rd_lane(i, 1);
		s.v[E_PS0 + i][0] = (u32)a, s.v[E_PS0 + i][1] = (u32)(a >> 32);
		s.v[E_PS1 + i][0] = (u32)b, s.v[E_PS1 + i][1] = (u32)(b >> 32);
		s.v[E_CR + i][0] = cr_bit(i);
	}
	s.v[E_SO][0] = xer.so;
	s.v[E_OV][0] = xer.ov;
	s.v[E_CA][0] = xer.ca;
	s.v[E_BC][0] = xer.byte_count;
	s.v[E_LR][0] = lr;
	s.v[E_CTR][0] = ctr;
	s.v[E_FPSCR][0] = fpscr;
	s.v[E_SRR0][0] = SRR0;
	s.v[E_SRR1][0] = SRR1;
	for (u32 i = 0; i < 8; i++)
		s.v[E_GQR + i][0] = GQR(i);
	s.v[E_HID2][0] = HID2;
	s.v[E_PC][0] = npc;
	s.v[E_RESV][0] = gc_ctx()->resv_addr;
	s.v[E_RESV][1] = gc_ctx()->resv_valid;
}
static void load(const st& s)
{
	for (u32 i = 0; i < 32; i++)
	{
		gpr[i] = s.v[i][0];
		wr_lane(i, 0, s.v[E_PS0 + i][0] | ((u64)s.v[E_PS0 + i][1] << 32));
		wr_lane(i, 1, s.v[E_PS1 + i][0] | ((u64)s.v[E_PS1 + i][1] << 32));
		cr_bit(i) = (u8)s.v[E_CR + i][0];
	}
	xer.so = s.v[E_SO][0];
	xer.ov = s.v[E_OV][0];
	xer.ca = s.v[E_CA][0];
	xer.byte_count = s.v[E_BC][0];
	lr = s.v[E_LR][0];
	ctr = s.v[E_CTR][0];
	fpscr_write(s.v[E_FPSCR][0]);
	SRR0 = s.v[E_SRR0][0];
	SRR1 = s.v[E_SRR1][0];
	for (u32 i = 0; i < 8; i++)
		GQR(i) = s.v[E_GQR + i][0];
	HID2 = s.v[E_HID2][0];
	npc = s.v[E_PC][0];
	gc_ctx()->resv_addr = s.v[E_RESV][0];
	gc_ctx()->resv_valid = s.v[E_RESV][1];
	mtag_gqr_changed();
}
static bool in(const regset& r, u32 e)
{
	static const u32 xs[] = { XS_SO, XS_OV, XS_CA, XS_BC, XS_LR, XS_CTR, XS_FPSCR, XS_SRR0, XS_SRR1 };
	if (e < E_PS0)
		return (r.gprs >> e) & 1;
	if (e < E_PS1)
		return (r.fps0 >> (e - E_PS0)) & 1;
	if (e < E_CR)
		return (r.fps1 >> (e - E_PS1)) & 1;
	if (e < E_SO)
		return (r.crbits >> (31 - (e - E_CR))) & 1;
	if (e < E_GQR)
		return (r.xs & xs[e - E_SO]) != 0;
	if (e < E_HID2)
		return (r.xs & (XS_GQR0 << (e - E_GQR))) != 0;
	if (e == E_HID2)
		return (r.xs & XS_HID2) != 0;
	if (e == E_PC)
		return (r.xs & XS_PC) != 0;
	return (r.xs & XS_RESV) != 0;
}
//a guest address : base + d (+-32k) is mapped ram , base + small too (indexed) , small + d isn't (dsi , skipped)
static u32 rnd_gpr(bool mem)
{
	if (mem)
		return (rng() & 1) ? 0x80108000 + (rng() & 0x3FFC) : 0x8000 + (rng() & 0x3FFC);
	return (rng() & 3) ? rng() : (rng() & 0xFF);
}
static void perturb(st& s, u32 e, bool mem)
{
	if (e < E_PS0)
		s.v[e][0] = rnd_gpr(mem);
	else if (e < E_CR)
		s.v[e][0] = rng(), s.v[e][1] = rng();
	else if (e < E_SO)
		s.v[e][0] ^= 1;
	else if (e <= E_CA)
		s.v[e][0] ^= 1;
	else if (e == E_BC)
		s.v[e][0] = rng() & 0x7F;
	else if (e == E_LR)
		s.v[e][0] = rng() & ~3u;
	else if (e == E_FPSCR)
		s.v[e][0] = rng() & ~FPSCR_NI;
	else if (e < E_GQR)
		s.v[e][0] = rng();
	else if (e < E_HID2)
		s.v[e][0] = rng() & 0x3F073F07;
	else if (e == E_HID2)
		s.v[e][0] ^= rng() & 0x00F00000;
	else if (e == E_RESV)
		s.v[e][1] ^= 1;
}

//runs op w at a fixed pc from s , false if it raised an exception
static bool run(u32 id, u32 w, const st& s, st& out)
{
	load(s);
	pc = 0x80003100;
	gc_ctx()->exc_taken = 0;
	cpu_op_table[id](w);
	if (gc_ctx()->exc_taken)
		return false;
	save(out);
	return true;
}

static const u32 sprs[] = { 1, 8, 9, 26, 27, 912, 913, 914, 915, 916, 917, 918, 919, 920, 272, 273 };

static int ud_tests()
{
	fails = 0;
	u32 ndef = 0, nuse = 0, ncov = 0;
	for (u32 id = 0; id < GOP_COUNT; id++)
	{
		const op_desc& o = desc(id);
		//exceptions / time / external , not handler local
		if (id == GOP_sc || id == GOP_rfi || id == GOP_mtmsr || id == GOP_icbi || id == GOP_eciwx || id == GOP_ecowx || (o.flags & F_TIME))
			continue;
		bool mem = (o.flags & (F_LOAD | F_STORE | F_CACHE)) != 0;
		u32 runs = 0;
		for (u32 t = 0; t < 400; t++)
		{
			u32 w = (rng() & ~o.mask) | o.key;
			if (id == GOP_mfspr || id == GOP_mtspr)
			{
				u32 n = sprs[rng() % 16];
				w = (w & ~(0x3FFu << 11)) | ((n & 0x1F) << 16) | ((n >> 5) << 11);
			}
			//ra0 = 0 , a negative d would hit the ipl area (unmapped , noisy)
			if (mem && !((w >> 16) & 31))
				w &= ~0x8800u;
			if (decode(w) != id)
				continue;
			//state : fp on , ps on , fe0/fe1 off (enabled fp exceptions don't trap , ve/ze still keep frD)
			msr = MSR_FP | MSR_IR | MSR_DR | MSR_RI | MSR_ME;
			HID2 = HID2_PSE | HID2_LSQE | HID2_WPE;
			for (u32 i = 0; i < 32; i++)
			{
				gpr[i] = rnd_gpr(mem);
				wr_lane(i, 0, rng64());
				wr_lane(i, 1, rng64() & 0xBFFFFFFFFFFFFFFFull);
				cr_bit(i) = rng() & 1;
			}
			xer.so = rng() & 1;
			xer.ov = rng() & 1;
			xer.ca = rng() & 1;
			xer.byte_count = rng() & 0x7F;
			lr = rng() & ~3u;
			ctr = (rng() & 1) ? rng() : (rng() & 3);
			for (u32 i = 0; i < 8; i++)
				GQR(i) = rng() & 0x3F073F07;
			//half the runs w/ random enables (ni off)
			fpscr_write(rng() & ((t & 1) ? ~FPSCR_NI : ~(FPSCR_NI | FPSCR_VE | FPSCR_OE | FPSCR_UE | FPSCR_ZE | FPSCR_XE)));
			gc_ctx()->resv_valid = rng() & 1;
			gc_ctx()->resv_addr = gpr[rng() & 31] & ~3u;
			npc = 0x80003104;
			st s, a, b;
			save(s);
			if (!run(id, w, s, a))
				continue;
			runs++;
			defuse u = ud(id, w);
			//ve/ze on : the fpr defs are may defs
			regset use = u.use;
			if (u.fpx0 && (s.v[E_FPSCR][0] & (FPSCR_VE | FPSCR_ZE)))
				use.fps0 |= u.def.fps0, use.fps1 |= u.def.fps1;
			for (u32 e = 0; e < E_COUNT; e++)
			{
				if (memcmp(s.v[e], a.v[e], sizeof(s.v[e])) != 0 && !in(u.def, e) && ndef++ < 4)
					printf("ud def : %s %08x changed slot %u , not in def\n", o.name, w, e);
			}
			u32 e;
			do
				e = rng() % E_COUNT;
			while (e == E_PC || in(use, e));
			st s2 = s;
			perturb(s2, e, mem);
			if (e == E_FPSCR && u.fpx0 && (s2.v[E_FPSCR][0] & (FPSCR_VE | FPSCR_ZE)))
				continue;
			if (!run(id, w, s2, b))
				continue;
			for (u32 k = 0; k < E_COUNT; k++)
			{
				if (in(u.def, k) && memcmp(a.v[k], b.v[k], sizeof(a.v[k])) != 0 && nuse++ < 4)
					printf("ud use : %s %08x , slot %u (not in use) changed def slot %u\n", o.name, w, e, k);
			}
		}
		ncov += runs != 0;
	}
	printf("ud : %u ops run , %u def , %u use mismatches\n", ncov, ndef, nuse);
	CHECK(ndef == 0 && nuse == 0);
	//every op but the 7 skipped and dcbz_l (hid2[lce] off) runs
	CHECK(ncov >= GOP_COUNT - 8);
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gisa_ud, ud_tests);
