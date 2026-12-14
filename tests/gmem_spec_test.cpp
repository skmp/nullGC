//phase 1 guest memory spec tests , written blind from the spec (no peeking at gmem/mem/_vmem)
//checks everything against a naive big endian byte array model
#include "unit.h"
#include "gc/gc.h"
#include "gc/mem/mem.h"
#include "gc/mem/gmem.h"
#include "gc/pi/pi.h"
#include "gc/gekko/regs.h"
#include "gc/gc_context.h"

#include <vector>

static int t_fail;
static int t_checks;
static const char* t_name = "";

#define T_REPORT(txt) do { t_fail++; if (t_fail<=64) printf("FAIL [%s] %s:%d : %s\n",t_name,__FILE__,__LINE__,txt); } while(0)
#define CHECK(c) do { t_checks++; if (!(c)) T_REPORT(#c); } while(0)
#define CHECK_EQ(a, b) do { u64 _a=(u64)(a),_b=(u64)(b); t_checks++; if (_a!=_b) { char _t[256]; snprintf(_t,sizeof(_t),"%s == %s : got %llx want %llx",#a,#b,(unsigned long long)_a,(unsigned long long)_b); T_REPORT(_t); } } while(0)
//same , w/ the address in the message (loops)
#define CHECK_AT(a, b, at) do { u64 _a=(u64)(a),_b=(u64)(b); t_checks++; if (_a!=_b) { char _t[256]; snprintf(_t,sizeof(_t),"%s == %s @%08x : got %llx want %llx",#a,#b,(u32)(at),(unsigned long long)_a,(unsigned long long)_b); T_REPORT(_t); } } while(0)

static const u32 ea_mirror[3] = { 0x00000000, 0x80000000, 0xC0000000 };

//naive be model of all of ram
static std::vector<u8> model;

static u64 m_rd(u32 pa, u32 n)
{
	u64 v = 0;
	for (u32 i = 0; i < n; i++)
		v = (v << 8) | model[pa + i];
	return v;
}
static void m_wr(u32 pa, u32 n, u64 v)
{
	for (u32 i = 0; i < n; i++)
		model[pa + n - 1 - i] = (u8)(v >> (8 * i));
}

static u64 rnd_state = 0x9E3779B97F4A7C15ull;
static u64 rnd()
{
	rnd_state = rnd_state * 6364136223846793005ull + 1442695040888963407ull;
	return rnd_state ^ (rnd_state >> 29);
}
static u64 sz_mask(u32 n)
{
	return n == 8 ? ~0ull : ((1ull << (8 * n)) - 1);
}

static u64 gm_rd(u32 pa, u32 n)
{
	switch (n)
	{
	case 1:
		return g_r8(pa);
	case 2:
		return g_r16(pa);
	case 4:
		return g_r32(pa);
	default:
		return g_r64(pa);
	}
}
static void gm_wr(u32 pa, u32 n, u64 v)
{
	switch (n)
	{
	case 1:
		g_w8(pa, (u8)v);
		break;
	case 2:
		g_w16(pa, (u16)v);
		break;
	case 4:
		g_w32(pa, (u32)v);
		break;
	default:
		g_w64(pa, v);
		break;
	}
}
//no masking on reads , upper bits must be zero
static u64 ea_rd(u32 ea, u32 n)
{
	switch (n)
	{
	case 1:
		return (u64)ReadMem8(ea);
	case 2:
		return (u64)ReadMem16(ea);
	case 4:
		return (u64)ReadMem32(ea);
	default:
		return (u64)ReadMem64(ea);
	}
}
static void ea_wr(u32 ea, u32 n, u64 v)
{
	switch (n)
	{
	case 1:
		WriteMem8(ea, (u8)v);
		break;
	case 2:
		WriteMem16(ea, (u16)v);
		break;
	case 4:
		WriteMem32(ea, (u32)v);
		break;
	default:
		WriteMem64(ea, v);
		break;
	}
}
static u64 slow_rd(u32 ea, u32 n)
{
	switch (n)
	{
	case 1:
		return (u64)mem_slow_r8(ea);
	case 2:
		return (u64)mem_slow_r16(ea);
	case 4:
		return (u64)mem_slow_r32(ea);
	default:
		return (u64)mem_slow_r64(ea);
	}
}
static void slow_wr(u32 ea, u32 n, u64 v)
{
	switch (n)
	{
	case 1:
		mem_slow_w8(ea, (u8)v);
		break;
	case 2:
		mem_slow_w16(ea, (u16)v);
		break;
	case 4:
		mem_slow_w32(ea, (u32)v);
		break;
	default:
		mem_slow_w64(ea, v);
		break;
	}
}

//push model -> ram / compare ram vs model , byte by byte via g_r8
static void sync_in(u32 pa, u32 len)
{
	g_copy_in(pa, &model[pa], len);
}
static void cmp_range(u32 pa, u32 len)
{
	for (u32 i = 0; i < len; i++)
		CHECK_AT(g_r8(pa + i), model[pa + i], pa + i);
}
//whole ram via g_copy_out , reports first mismatch only
static void cmp_all()
{
	std::vector<u8> t(RAM_SIZE);
	g_copy_out(&t[0], 0, RAM_SIZE);
	t_checks++;
	for (u32 i = 0; i < RAM_SIZE; i++)
	{
		if (t[i] != model[i])
		{
			char m[128];
			snprintf(m, sizeof(m), "ram/model mismatch @%08x : got %02x want %02x", i, t[i], model[i]);
			T_REPORT(m);
			return;
		}
	}
}
static void snap_all()
{
	g_copy_out(&model[0], 0, RAM_SIZE);
}

//1. composition of u16/u32/u64 from guest bytes , and the reverse
static void t_compose()
{
	t_name = "compose";
	static const u32 at[] = { 0x1000, 0xFFFC, 0xFFFD, 0xFFFE, 0xFFFF, 0x3FFF, RAM_SIZE - 8 };
	for (u32 k = 0; k < sizeof(at) / sizeof(at[0]); k++)
	{
		u8 b[8] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08 };
		u32 pa = at[k];
		g_copy_in(pa, b, 8);
		CHECK_AT(g_r8(pa), 0x01, pa);
		CHECK_AT(g_r8(pa + 7), 0x08, pa);
		CHECK_AT(g_r16(pa), 0x0102, pa);
		CHECK_AT(g_r16(pa + 1), 0x0203, pa);
		CHECK_AT(g_r32(pa), 0x01020304, pa);
		CHECK_AT(g_r32(pa + 3), 0x04050607, pa);
		CHECK_AT(g_r64(pa), 0x0102030405060708ull, pa);

		g_w32(pa, 0xAABBCCDD);
		g_w16(pa + 4, 0xEEFF);
		g_w8(pa + 6, 0x11);
		g_w8(pa + 7, 0x22);
		u8 o[8];
		g_copy_out(o, pa, 8);
		static const u8 want[8] = { 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x11, 0x22 };
		for (int i = 0; i < 8; i++)
			CHECK_AT(o[i], want[i], pa + i);
		CHECK_AT(g_r64(pa), 0xAABBCCDDEEFF1122ull, pa);

		g_w64(pa, 0x8899AABBCCDDEEFFull);
		CHECK_AT(g_r32(pa), 0x8899AABB, pa);
		CHECK_AT(g_r32(pa + 4), 0xCCDDEEFF, pa);
		CHECK_AT(g_r8(pa), 0x88, pa);
		CHECK_AT(g_r8(pa + 7), 0xFF, pa);
	}
}

//2. a native load at gptr(pa,n) is the guest value (single load/store contract)
static void t_gptr()
{
	t_name = "gptr";
	static const u32 at[] = { 0, 1, 2, 3, 4, 0x7FF, 0xFFFE, 0x10001, RAM_SIZE - 8, RAM_SIZE - 9 };
	for (u32 k = 0; k < sizeof(at) / sizeof(at[0]); k++)
	{
		u32 pa = at[k];
		u8 b[8];
		for (int i = 0; i < 8; i++)
			b[i] = (u8)(0x31 + i * 0x11 + pa);
		g_copy_in(pa, b, 8);
		u8 v8;
		u16 v16;
		u32 v32;
		u64 v64;
		memcpy(&v8, gptr(pa, 1), 1);
		memcpy(&v16, gptr(pa, 2), 2);
		memcpy(&v32, gptr(pa, 4), 4);
		memcpy(&v64, gptr(pa, 8), 8);
		CHECK_AT(v8, g_r8(pa), pa);
		CHECK_AT(v16, g_r16(pa), pa);
		CHECK_AT(v32, g_r32(pa), pa);
		CHECK_AT(v64, g_r64(pa), pa);
		CHECK_AT(v32, ((u32)b[0] << 24) | ((u32)b[1] << 16) | ((u32)b[2] << 8) | b[3], pa);

		//and stores through it
		u8 prev = pa > 0 ? g_r8(pa - 1) : 0;
		v32 = 0xC0FFEE11;
		memcpy(gptr(pa, 4), &v32, 4);
		CHECK_AT(g_r8(pa), 0xC0, pa);
		CHECK_AT(g_r8(pa + 3), 0x11, pa);
		CHECK_AT(g_r8(pa + 4), b[4], pa);
		if (pa > 0)
			CHECK_AT(g_r8(pa - 1), prev, pa);
		v16 = 0x5AA5;
		memcpy(gptr(pa + 1, 2), &v16, 2);
		CHECK_AT(g_r16(pa + 1), 0x5AA5, pa);
		CHECK_AT(g_r8(pa + 1), 0x5A, pa);
		v64 = 0x0102030405060708ull;
		memcpy(gptr(pa, 8), &v64, 8);
		CHECK_AT(g_r8(pa), 0x01, pa);
		CHECK_AT(g_r8(pa + 7), 0x08, pa);
	}
}

//3. every size x every alignment , g_* and ea paths , vs the model
static void t_sizes()
{
	t_name = "sizes";
	//4k , 64k , 1m boundaries , ram start and ram end
	static const u32 win[] = { 0, 0x0FF0, 0xFFF0, 0x1FFF0, 0xFFFF0, 0x7FFFF0, RAM_SIZE - 32 };
	static const u32 sz[] = { 1, 2, 4, 8 };
	for (u32 w = 0; w < sizeof(win) / sizeof(win[0]); w++)
	{
		u32 lo = win[w] >= 16 ? win[w] - 16 : 0;
		u32 hi = win[w] + 32 + 16 <= RAM_SIZE ? win[w] + 32 + 16 : RAM_SIZE;
		for (u32 s = 0; s < 4; s++)
		{
			u32 n = sz[s];
			for (u32 o = 0; o + n <= 32; o++)
			{
				for (u32 path = 0; path < 4; path++)
				{
					for (u32 i = lo; i < hi; i++)
						model[i] = (u8)rnd();
					sync_in(lo, hi - lo);

					u32 pa = win[w] + o;
					u64 v = rnd() & sz_mask(n);
					if (path == 0)
						gm_wr(pa, n, v);
					else
						ea_wr(ea_mirror[path - 1] | pa, n, v);
					m_wr(pa, n, v);
					cmp_range(lo, hi - lo);

					//read back every size at every offset , through a different path
					for (u32 rs = 0; rs < 4; rs++)
					{
						u32 rn = sz[rs];
						for (u32 ra = lo; ra + rn <= hi; ra++)
						{
							u64 want = m_rd(ra, rn);
							CHECK_AT(gm_rd(ra, rn), want, ra);
							CHECK_AT(ea_rd(ea_mirror[(path + ra) % 3] | ra, rn), want, ra);
						}
					}
				}
			}
		}
	}
}

//4. random ops over all of ram , then a full compare
static void t_fuzz()
{
	t_name = "fuzz";
	g_fill(0, 0, RAM_SIZE);
	memset(&model[0], 0, RAM_SIZE);
	for (u32 i = 0; i < 200000; i++)
	{
		u64 r = rnd();
		u32 n = 1 << (r & 3);
		u32 pa;
		//half of em near interesting boundaries
		if (r & 4)
			pa = (u32)((r >> 8) % (RAM_SIZE - n + 1));
		else
			pa = (u32)(((r >> 8) & ~0xFFFFull) % RAM_SIZE) + (u32)((r >> 40) & 15) - 8;
		if (pa > RAM_SIZE - n)
			pa = RAM_SIZE - n;
		u64 v = rnd() & sz_mask(n);
		u32 path = (r >> 5) & 3;
		if (path == 0)
			gm_wr(pa, n, v);
		else
			ea_wr(ea_mirror[path - 1] | pa, n, v);
		m_wr(pa, n, v);

		u32 rn = 1 << ((r >> 60) & 3);
		u32 ra = pa + n >= rn ? pa + n - rn : 0;
		if (ra > RAM_SIZE - rn)
			ra = RAM_SIZE - rn;
		u64 want = m_rd(ra, rn);
		if ((r >> 59) & 1)
			CHECK_AT(gm_rd(ra, rn), want, ra);
		else
			CHECK_AT(ea_rd(ea_mirror[(r >> 57) % 3] | ra, rn), want, ra);
		if (t_fail > 32)
			break;
	}
	cmp_all();
}

//5. bulk copy/fill , byte order and neighbours
static void t_bulk()
{
	t_name = "bulk";
	static const u32 at[] = { 1, 0x1003, 0x2000, 0xFFF7, 0x12345, RAM_SIZE - 301 };
	static const u32 ln[] = { 1, 2, 3, 4, 5, 7, 8, 9, 31, 32, 33, 63, 64, 65, 300 };
	std::vector<u8> src(300), dst(300);
	for (u32 a = 0; a < sizeof(at) / sizeof(at[0]); a++)
	{
		for (u32 l = 0; l < sizeof(ln) / sizeof(ln[0]); l++)
		{
			u32 pa = at[a], len = ln[l];
			g_fill(pa - 1, 0xA5, len + 2);
			for (u32 i = 0; i < len; i++)
				src[i] = (u8)rnd();
			g_copy_in(pa, &src[0], len);
			for (u32 i = 0; i < len; i++)
				CHECK_AT(g_r8(pa + i), src[i], pa + i);
			CHECK_AT(g_r8(pa - 1), 0xA5, pa - 1);
			CHECK_AT(g_r8(pa + len), 0xA5, pa + len);
			if (len >= 4)
				CHECK_AT(g_r32(pa), ((u32)src[0] << 24) | ((u32)src[1] << 16) | ((u32)src[2] << 8) | src[3], pa);

			memset(&dst[0], 0x5C, 300);
			g_copy_out(&dst[0], pa, len);
			for (u32 i = 0; i < len; i++)
				CHECK_AT(dst[i], src[i], pa + i);
			if (len < 300)
				CHECK_AT(dst[len], 0x5C, pa + len);

			//copy_out of an unaligned sub range
			if (len >= 3)
			{
				memset(&dst[0], 0, 300);
				g_copy_out(&dst[0], pa + 1, len - 2);
				for (u32 i = 0; i < len - 2; i++)
					CHECK_AT(dst[i], src[i + 1], pa + 1 + i);
			}

			g_fill(pa, 0x3C, len);
			for (u32 i = 0; i < len; i++)
				CHECK_AT(g_r8(pa + i), 0x3C, pa + i);
			CHECK_AT(g_r8(pa - 1), 0xA5, pa - 1);
			CHECK_AT(g_r8(pa + len), 0xA5, pa + len);
		}
	}

	//big , across a bunch of 64k pages , odd start/len
	u32 big = 3 * 65536 + 13, pa = 0x2FFF3;
	std::vector<u8> bs(big), bd(big);
	for (u32 i = 0; i < big; i++)
		bs[i] = (u8)(i * 7 + (i >> 8));
	g_copy_in(pa, &bs[0], big);
	g_copy_out(&bd[0], pa, big);
	CHECK(memcmp(&bs[0], &bd[0], big) == 0);
	CHECK_EQ(g_r32(pa + 65536), ((u32)bs[65536] << 24) | ((u32)bs[65537] << 16) | ((u32)bs[65538] << 8) | bs[65539]);

	//whole ram fill , ends
	g_fill(0, 0x77, RAM_SIZE);
	CHECK_EQ(g_r32(0), 0x77777777);
	CHECK_EQ(g_r64(RAM_SIZE - 8), 0x7777777777777777ull);
	CHECK_EQ(g_r8(RAM_SIZE - 1), 0x77);
	CHECK_EQ(g_r8(RAM_SIZE / 2 + 3), 0x77);
}

//6. ea translation : mirrors , ram end , no aliasing above ram / 0xE0000000
static void t_ea()
{
	t_name = "ea";
	static const u32 at[] = { 0, 4, 0x3100, 0x10000, 0xFFFFC, RAM_SIZE - 8 };
	for (u32 k = 0; k < sizeof(at) / sizeof(at[0]); k++)
	{
		u32 pa = at[k];
		for (u32 m = 0; m < 3; m++)
		{
			u32 v = 0x10203040 + m * 0x01010101 + pa;
			WriteMem32(ea_mirror[m] | pa, v);
			CHECK_AT(g_r32(pa), v, pa);
			for (u32 r = 0; r < 3; r++)
				CHECK_AT(ReadMem32(ea_mirror[r] | pa), v, pa);
			u64 v64 = 0x0123456789ABCDEFull ^ ((u64)m << 56) ^ pa;
			WriteMem64(ea_mirror[m] | pa, v64);
			CHECK_AT(g_r64(pa), v64, pa);
			CHECK_AT(ReadMem64(ea_mirror[(m + 1) % 3] | pa), v64, pa);
			CHECK_AT(ReadMem16(ea_mirror[(m + 2) % 3] | (pa + 6)), (u16)v64, pa);
			CHECK_AT(ReadMem8(ea_mirror[m] | (pa + 7)), (u8)v64, pa);
		}
		g_w32(pa, 0xFEEDFACE);
		CHECK_AT(g_fetch32(0x80000000 | pa), 0xFEEDFACE, pa);
	}

	//0xE0000000+ must never land in low ram (mask 0x1FFFFFFF or 0x01FFFFFF would alias it)
	static const u32 e_off[] = { 0, 0x10, 0x1000, 0x3FFC };
	for (u32 k = 0; k < sizeof(e_off) / sizeof(e_off[0]); k++)
	{
		u32 o = e_off[k];
		g_w32(o, 0xDEADBEEF);
		g_w32(o + 4, 0xCAFEBABE);
		WriteMem32(0xE0000000 + o, 0x11111111);
		WriteMem8(0xE0000000 + o + 4, 0x22);
		WriteMem16(0xE0000000 + o + 6, 0x3333);
		CHECK_AT(g_r32(o), 0xDEADBEEF, o);
		CHECK_AT(g_r32(o + 4), 0xCAFEBABE, o + 4);
		CHECK(ReadMem32(0xE0000000 + o) != 0xDEADBEEF);
		mem_slow_w32(0xE0000000 + o, 0x44444444);
		CHECK_AT(g_r32(o), 0xDEADBEEF, o);
	}

	//past 24mb : 0x01800000.. is unmapped , must not wrap into ram
	g_w32(0x20, 0x13572468);
	g_w32(0x800020, 0x24681357);
	WriteMem32(0x81800020, 0x99999999);
	WriteMem32(0x01800020, 0x99999999);
	CHECK_EQ(g_r32(0x20), 0x13572468);
	CHECK_EQ(g_r32(0x800020), 0x24681357);
}

//7. mmio routing : pi regs through ea/phys/slow path , ram untouched
static const u32 PI_FIFO_BASE = 0xCC00300C;
static const u32 PI_FIFO_END = 0xCC003010;
static const u32 PI_FIFO_WPTR = 0xCC003014;
static const u32 GATHER = 0xCC008000;

static void t_mmio()
{
	t_name = "mmio";
	for (u32 i = 0; i < RAM_SIZE; i += 4)
		m_wr(i, 4, i ^ 0x5A5A0000);
	sync_in(0, RAM_SIZE);

	WriteMem32(PI_FIFO_BASE, 0x00200000);
	WriteMem32(PI_FIFO_END, 0x00280000);
	WriteMem32(PI_FIFO_WPTR, 0x00240000);
	CHECK_EQ(ReadMem32(PI_FIFO_BASE), 0x00200000);
	CHECK_EQ(ReadMem32(PI_FIFO_END), 0x00280000);
	CHECK_EQ(ReadMem32(PI_FIFO_WPTR) & 0x1FFFFFFF, 0x00240000);
	//physical alias of the mmio space
	CHECK_EQ(ReadMem32(PI_FIFO_BASE & 0x1FFFFFFF), 0x00200000);
	WriteMem32(PI_FIFO_END & 0x1FFFFFFF, 0x00290000);
	CHECK_EQ(ReadMem32(PI_FIFO_END), 0x00290000);
	//slow path abi hits the same regs
	mem_slow_w32(PI_FIFO_BASE, 0x00210000);
	CHECK_EQ(ReadMem32(PI_FIFO_BASE), 0x00210000);
	CHECK_EQ(mem_slow_r32(PI_FIFO_BASE), 0x00210000);
	CHECK_EQ(slow_rd(PI_FIFO_END, 4), 0x00290000);

	//nothing above landed in ram (0x0C00300C & 0x01FFFFFF == 0x300C etc)
	cmp_all();
	CHECK_EQ(g_r32(0x300C), 0x300C ^ 0x5A5A0000);
	CHECK_EQ(g_r32(0x3010), 0x3010 ^ 0x5A5A0000);
}

//8. gather pipe : be byte stream at the pi fifo wptr , advance , wrap
static std::vector<u8> gp_exp;
static void gp_put(u32 n, u64 v, bool slow)
{
	if (slow)
		slow_wr(GATHER, n, v);
	else
		ea_wr(GATHER, n, v);
	for (u32 i = 0; i < n; i++)
		gp_exp.push_back((u8)(v >> (8 * (n - 1 - i))));
}
static u32 gp_wptr()
{
	//allow a wrap toggle bit , only the address matters here
	return ReadMem32(PI_FIFO_WPTR) & 0x1FFFFFFF;
}
//pops one burst off the expected stream into the model at dst
static void gp_land(u32 dst)
{
	verify(gp_exp.size() >= 32);
	for (u32 i = 0; i < 32; i++)
		model[dst + i] = gp_exp[i];
	gp_exp.erase(gp_exp.begin(), gp_exp.begin() + 32);
}

static void t_gather()
{
	t_name = "gather";
	mem_reset();
	pi_reset();
	gp_exp.clear();

	//4 burst ring , end libogc style (base+size-4) so '>=' and '>' wrap agree
	const u32 fb = 0x00300000;
	const u32 fe = fb + 4 * 32 - 4;
	g_fill(0, 0x00, RAM_SIZE);
	g_fill(fb - 64, 0xEE, 64 + 4 * 32 + 128);
	WriteMem32(PI_FIFO_BASE, fb);
	WriteMem32(PI_FIFO_END, fe);
	WriteMem32(PI_FIFO_WPTR, fb);
	snap_all();
	CHECK_EQ(gp_wptr(), fb);

	//burst 1 : every size mixed
	gp_put(1, 0x10, false);
	gp_put(1, 0x11, false);
	gp_put(2, 0x1213, false);
	gp_put(4, 0x14151617, false);
	gp_put(8, 0x18191A1B1C1D1E1Full, false);
	gp_put(4, 0x20212223, false);
	gp_put(2, 0x2425, false);
	gp_put(1, 0x26, false);
	gp_put(1, 0x27, false);
	//24 bytes in , nothing written yet
	CHECK_EQ(gp_wptr(), fb);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);
	gp_put(8, 0x28292A2B2C2D2E2Full, false);
	gp_land(fb);
	CHECK_EQ(gp_wptr(), fb + 32);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);
	CHECK_EQ(g_r32(fb), 0x10111213);
	CHECK_EQ(g_r64(fb + 8), 0x18191A1B1C1D1E1Full);
	CHECK_EQ(g_r8(fb + 31), 0x2F);

	//burst 2 : 64 bit stores only (stfd / psq_st)
	for (u32 i = 0; i < 4; i++)
		gp_put(8, 0x4041424344454647ull + i * 0x0808080808080808ull, false);
	gp_land(fb + 32);
	CHECK_EQ(gp_wptr(), fb + 64);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);

	//bursts 3/4 : a u64 straddling the burst edge
	for (u32 i = 0; i < 7; i++)
		gp_put(4, 0x50515253 + i * 0x04040404, false);
	CHECK_EQ(gp_wptr(), fb + 64);
	gp_put(8, 0x6061626364656667ull, false);
	gp_land(fb + 64);
	CHECK_EQ(gp_wptr(), fb + 96);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);
	for (u32 i = 0; i < 7; i++)
		gp_put(4, 0x70717273 + i * 0x04040404, false);
	gp_land(fb + 96);
	//4 bursts in a 4 burst ring , back to base
	CHECK_EQ(gp_wptr(), fb);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);

	//bursts 5/6 : bytes w/ a u16 straddling , overwrites burst 1 after the wrap
	for (u32 i = 0; i < 31; i++)
		gp_put(1, 0x80 + i, false);
	gp_put(2, 0xA0A1, false);
	gp_land(fb);
	CHECK_EQ(gp_wptr(), fb + 32);
	for (u32 i = 0; i < 31; i++)
		gp_put(1, 0xB0 + i, false);
	gp_land(fb + 32);
	CHECK_EQ(gp_wptr(), fb + 64);
	cmp_range(fb - 64, 64 + 4 * 32 + 128);
	CHECK_EQ(g_r16(fb + 31), 0xA0A1);

	//burst 7 : through the slow path abi (jit thunks)
	gp_put(1, 0xC0, true);
	gp_put(1, 0xC1, true);
	gp_put(2, 0xC2C3, true);
	gp_put(4, 0xC4C5C6C7, true);
	gp_put(8, 0xC8C9CACBCCCDCECFull, true);
	gp_put(8, 0xD0D1D2D3D4D5D6D7ull, true);
	gp_put(4, 0xD8D9DADB, true);
	gp_put(2, 0xDCDD, true);
	gp_put(1, 0xDE, true);
	gp_put(1, 0xDF, true);
	gp_land(fb + 64);
	CHECK_EQ(gp_wptr(), fb + 96);

	//burst 8 : unaligned u32s (fill 1,5,9..) via a leading byte
	gp_put(1, 0xE0, false);
	for (u32 i = 0; i < 7; i++)
		gp_put(4, 0xE1E2E3E4 + i, false);
	gp_put(2, 0xEEEF, false);
	gp_put(1, 0xF0, false);
	gp_land(fb + 96);
	CHECK_EQ(gp_wptr(), fb);
	CHECK(gp_exp.size() == 0);

	//nothing else in ram changed (gather addr 0x0C008000 must not hit 0x8000)
	cmp_all();

	//rebase mid stream is not tested , but a fresh ring at another spot is
	const u32 fb2 = 0x00001000;
	WriteMem32(PI_FIFO_BASE, fb2);
	WriteMem32(PI_FIFO_END, fb2 + 2 * 32 - 4);
	WriteMem32(PI_FIFO_WPTR, fb2 + 32);
	for (u32 i = 0; i < 16; i++)
		gp_put(4, 0x01020304 * (i + 1), false);
	gp_land(fb2 + 32);
	gp_land(fb2);
	CHECK_EQ(gp_wptr(), fb2 + 32);
	cmp_all();
}

//9. context : position vs mem_base , cpu reg offsets , isolation from guest word 0
#if !HOST_BIG_ENDIAN
static long ctx_off(const void* p)
{
	return (long)((const u8*)p - mem_base);
}
static void chk_reach(const char* what, const void* p, u32 size, u32 step, long lim)
{
	long lo = ctx_off(p);
	long hi = lo + (long)size - (long)step;
	t_checks++;
	if (lo < -lim || lo > lim || hi < -lim || hi > lim)
	{
		char m[160];
		snprintf(m, sizeof(m), "%s at base%+ld..%+ld , out of +-%ld", what, lo, hi, lim);
		T_REPORT(m);
	}
}
#endif

static void t_context()
{
	t_name = "context";
	u8* c = (u8*)gc_ctx();
#if HOST_BIG_ENDIAN
	CHECK(c + sizeof(gc_context) <= mem_base);
	CHECK(c + sizeof(gc_context) + 4096 > mem_base);
#else
	CHECK(c == mem_base + 4);
#endif
	CHECK(c != 0);

	//arm imm reach , le hosts (the dynarec targets)
#if !HOST_BIG_ENDIAN
	chk_reach("fpr", &fpr[0], 32 * 16, 8, 1020);
	chk_reach("gpr", &gpr[0], 32 * 4, 4, 4095);
	chk_reach("pc", &pc, 4, 4, 4095);
	chk_reach("msr", &msr, 4, 4, 4095);
	chk_reach("xer", &xer, 4, 4, 4095);
	chk_reach("cr", &cr[0], sizeof(cr_struct) * 8, 4, 4095);
	chk_reach("lr", &lr, 4, 4, 4095);
	chk_reach("ctr", &ctr, 4, 4, 4095);
#endif
	//regs live in the context struct
	CHECK((u8*)&gpr[0] >= c && (u8*)&gpr[0] < c + sizeof(gc_context));
	CHECK((u8*)&pc >= c && (u8*)&pc < c + sizeof(gc_context));
	CHECK((u8*)&fpr[0] >= c && (u8*)&fpr[0] < c + sizeof(gc_context));
	CHECK((u8*)&lr >= c && (u8*)&lr < c + sizeof(gc_context));

	//guest word 0 sits right next to the context , stomp both ways
	u32 sg[32];
	u32 spc = pc;
	fpr_pair sf0 = fpr[0];
	for (int i = 0; i < 32; i++)
		sg[i] = gpr[i];
	g_w32(0, 0xFFFFFFFF);
	g_w64(0, 0xFFFFFFFFFFFFFFFFull);
	g_w16(2, 0xFFFF);
	g_w8(3, 0xFF);
	g_fill(0, 0xFF, 16);
	WriteMem64(0x80000000, 0xFFFFFFFFFFFFFFFFull);
	WriteMem32(0xC0000000, 0xFFFFFFFF);
	u8 ff[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	g_copy_in(0, ff, 8);
	for (int i = 0; i < 32; i++)
		CHECK_AT(gpr[i], sg[i], i);
	CHECK_EQ(pc, spc);
	CHECK(memcmp(&fpr[0], &sf0, sizeof(sf0)) == 0);

	g_w64(0, 0x0011223344556677ull);
	for (int i = 0; i < 32; i++)
		gpr[i] = 0xA5A5A5A5;
	pc = 0xA5A5A5A5;
	memset(&fpr[0], 0xA5, sizeof(fpr_pair));
	CHECK_EQ(g_r64(0), 0x0011223344556677ull);
	CHECK_EQ(ReadMem32(0x80000000), 0x00112233);
	CHECK_EQ(g_r8(0), 0x00);
	CHECK_EQ(g_r8(3), 0x33);
	for (int i = 0; i < 32; i++)
		gpr[i] = sg[i];
	pc = spc;
	fpr[0] = sf0;

	//ram end is the other edge of the allocation
	g_w64(RAM_SIZE - 8, 0x8877665544332211ull);
	CHECK_EQ(g_r64(RAM_SIZE - 8), 0x8877665544332211ull);
	CHECK_EQ(ReadMem32(0x80000000 + RAM_SIZE - 4), 0x44332211);
	CHECK_EQ(g_fetch32(0x80000000 + RAM_SIZE - 4), 0x44332211);
}

static int gmem_spec_tests()
{
	t_fail = 0;
	t_checks = 0;
	CHECK(mem_base != 0);
	if (!mem_base)
		return t_fail;
	model.assign(RAM_SIZE, 0);

	t_compose();
	t_gptr();
	t_sizes();
	t_bulk();
	t_ea();
	t_fuzz();
	t_mmio();
	t_gather();
	t_context();

	printf("gmem_spec_tests: %d checks , %d failed\n", t_checks, t_fail);
	return t_fail;
}
UNIT_TEST(gmem_spec, gmem_spec_tests);
