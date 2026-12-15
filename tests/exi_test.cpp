//exi : csr semantics , immediate/dma transfers + their timing , ipl rtc/sram/uart/rom fonts , ad16 , usb gecko ,
//interrupts to the pi
#include "unit.h"
#include "gc/gc.h"
#include "gc/gc_config.h"
#include "gc/sched.h"
#include "gc/cpu_if.h"
#include "gc/pi/pi.h"
#include "gc/exi/exi.h"
#include "gc/exi/exi_dev.h"
#include "gc/mem/mem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define EXI(ch, r) (0xCC006800 + (ch) * EXI_CHAN_SIZE + (r))
#define CLK8 (3 << EXI_CSR_CLK_SH)
#define CS(d) (1 << (EXI_CSR_CS_SH + (d)))
#define IMM(rw, n) (EXI_CR_TSTART | ((rw) << EXI_CR_RW_SH) | (((n) - 1) << EXI_CR_TLEN_SH))
#define DMA(rw) (EXI_CR_TSTART | EXI_CR_DMA | ((rw) << EXI_CR_RW_SH))

static char con[256];
static u32 ncon;
static void con_cap(u8 c)
{
	if (ncon < sizeof(con) - 1)
		con[ncon++] = (char)c;
	con[ncon] = 0;
}

//runs events until ch is idle , returns the cycles it took
static u64 wait(u32 ch)
{
	u64 t0 = sched_now();
	for (u32 i = 0; i < 100000 && (ReadMem32(EXI(ch, EXI_CR)) & EXI_CR_TSTART); i++)
	{
		if (sched_next > sched_cyc)
			sched_cyc = sched_next;
		sched_run_due();
	}
	return sched_now() - t0;
}

static u32 imm(u32 ch, u32 v, u32 rw, u32 n)
{
	WriteMem32(EXI(ch, EXI_DATA), v);
	WriteMem32(EXI(ch, EXI_CR), IMM(rw, n));
	wait(ch);
	return ReadMem32(EXI(ch, EXI_DATA));
}

static void t_timing()
{
	//8 clocks a byte : 486 gekko cycles a clock at 1 mhz
	CHECK(exi_xfer_cycles(1, 0) == 3888);
	CHECK(exi_xfer_cycles(4, 5) == 486);
	CHECK(exi_xfer_cycles(64, 3) == 31104);
	CHECK(exi_xfer_cycles(1, 5) == 122);
	CHECK(exi_xfer_cycles(1, 7) == 122);
}

static void t_csr()
{
	gc_reset(0x80003100);
	CHECK((ReadMem32(EXI(0, EXI_CSR)) & ~EXI_CSR_ROMDIS) == 0);
	WriteMem32(EXI(0, EXI_CSR), 0xFFFFFFFF);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) == (EXI_CSR_RW | EXI_CSR_ROMDIS));
	//romdis sticks , ch1 has none , no card : no ext
	WriteMem32(EXI(0, EXI_CSR), 0);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) == EXI_CSR_ROMDIS);
	WriteMem32(EXI(1, EXI_CSR), 0xFFFFFFFF);
	CHECK(ReadMem32(EXI(1, EXI_CSR)) == EXI_CSR_RW);
	WriteMem32(EXI(1, EXI_CSR), 0);
	//mar/len 32 byte units
	WriteMem32(EXI(2, EXI_MAR), 0xFFFFFFFF);
	WriteMem32(EXI(2, EXI_LEN), 0x1234567F);
	CHECK(ReadMem32(EXI(2, EXI_MAR)) == EXI_DMA_MASK);
	CHECK(ReadMem32(EXI(2, EXI_LEN)) == 0x02345660);
	//attach latches extint , the enable routes it to the pi
	exi_set_attached(0, true);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) == (EXI_CSR_ROMDIS | EXI_CSR_EXT | EXI_CSR_EXTINT));
	CHECK(!(ReadMem32(0xCC003000) & PI_INT_EXI));
	WriteMem32(EXI(0, EXI_CSR), EXI_CSR_EXTMSK);
	CHECK(ReadMem32(0xCC003000) & PI_INT_EXI);
	WriteMem32(EXI(0, EXI_CSR), EXI_CSR_EXTMSK | EXI_CSR_EXTINT);
	CHECK(!(ReadMem32(0xCC003000) & PI_INT_EXI));
	CHECK(ReadMem32(EXI(0, EXI_CSR)) == (EXI_CSR_ROMDIS | EXI_CSR_EXT | EXI_CSR_EXTMSK));
	exi_set_attached(0, false);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) == (EXI_CSR_ROMDIS | EXI_CSR_EXTMSK | EXI_CSR_EXTINT));
	CHECK(ReadMem32(0xCC003000) & PI_INT_EXI);
	gc_reset(0x80003100);
	CHECK(!(ReadMem32(0xCC003000) & PI_INT_EXI));
}

static void t_rtc_irq()
{
	gc_cfg.rtc_set = true;
	gc_cfg.rtc = 0x12345678;
	gc_reset(0x80003100);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1) | EXI_CSR_TCMSK);
	WriteMem32(EXI(0, EXI_DATA), 0x20000000);
	WriteMem32(EXI(0, EXI_CR), IMM(EXI_WRITE, 4));
	//busy , not done before 4 bytes at 8 mhz
	CHECK(ReadMem32(EXI(0, EXI_CR)) == IMM(EXI_WRITE, 4));
	CHECK(!(ReadMem32(EXI(0, EXI_CSR)) & EXI_CSR_TCINT));
	sched_cyc += exi_xfer_cycles(4, 3) - 1;
	sched_run_due();
	CHECK(ReadMem32(EXI(0, EXI_CR)) & EXI_CR_TSTART);
	//writes while busy are dropped
	WriteMem32(EXI(0, EXI_CR), 0);
	CHECK(ReadMem32(EXI(0, EXI_CR)) & EXI_CR_TSTART);
	sched_cyc++;
	sched_run_due();
	CHECK(ReadMem32(EXI(0, EXI_CR)) == IMM(EXI_WRITE, 4) - EXI_CR_TSTART);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) & EXI_CSR_TCINT);
	CHECK(ReadMem32(0xCC003000) & PI_INT_EXI);
	//a narrow write does not ack , a write of 1 does
	WriteMem8(EXI(0, EXI_CSR) + 3, EXI_CSR_TCMSK);
	CHECK(ReadMem32(EXI(0, EXI_CSR)) & EXI_CSR_TCINT);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1) | EXI_CSR_TCMSK | EXI_CSR_TCINT);
	CHECK(!(ReadMem32(EXI(0, EXI_CSR)) & EXI_CSR_TCINT));
	CHECK(!(ReadMem32(0xCC003000) & PI_INT_EXI));
	//rtc read , 2 s later it reads 2 more
	CHECK(imm(0, 0, EXI_READ, 4) == 0x12345678);
	WriteMem32(EXI(0, EXI_CSR), CLK8);
	sched_cyc += 2ull * GEKKO_CLOCK;
	sched_run_due();
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x20000000, EXI_WRITE, 4);
	CHECK(imm(0, 0, EXI_READ, 4) == 0x1234567A);
	CHECK(exi_rtc_now() == 0x1234567A);
	//set it , msb first in 1 byte transfers
	WriteMem32(EXI(0, EXI_CSR), CLK8);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0xA0000000, EXI_WRITE, 4);
	imm(0, 0x00000000, EXI_WRITE, 1);
	imm(0, 0x01000000, EXI_WRITE, 1);
	imm(0, 0x02000000, EXI_WRITE, 1);
	imm(0, 0x03000000, EXI_WRITE, 1);
	CHECK(exi_rtc_now() == 0x00010203);
	//a short read keeps the low bytes of data
	WriteMem32(EXI(0, EXI_CSR), CLK8);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x20000000, EXI_WRITE, 4);
	CHECK(imm(0, 0x55555555, EXI_READ, 2) == 0x00015555);
	WriteMem32(EXI(0, EXI_CSR), 0);
	gc_cfg.rtc_set = false;
}

static void t_sram()
{
	gc_reset(0x80003100);
	u8 s[64];
	memcpy(s, exi_sram(), 64);
	exi_sram_checksum(s);
	CHECK(memcmp(s, exi_sram(), 64) == 0);
	//dma read : 64 bytes into ram
	g_fill(0x1000, 0xEE, 64);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x20000100, EXI_WRITE, 4);
	WriteMem32(EXI(0, EXI_MAR), 0x1000);
	WriteMem32(EXI(0, EXI_LEN), 64);
	WriteMem32(EXI(0, EXI_CR), DMA(EXI_READ));
	CHECK(wait(0) == exi_xfer_cycles(64, 3));
	g_copy_out(s, 0x1000, 64);
	CHECK(memcmp(s, exi_sram(), 64) == 0);
	CHECK(ReadMem32(EXI(0, EXI_MAR)) == 0x1000 && ReadMem32(EXI(0, EXI_LEN)) == 64);
	WriteMem32(EXI(0, EXI_CSR), 0);
	//immediate read from an offset
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x20000100 + (0x10 << 6), EXI_WRITE, 4);
	CHECK(imm(0, 0, EXI_READ, 4) == (u32)((s[0x10] << 24) | (s[0x11] << 16) | (s[0x12] << 8) | s[0x13]));
	WriteMem32(EXI(0, EXI_CSR), 0);
	//dma write of the language byte (+ the bytes after it)
	g_copy_out(s, 0x1000, 64);
	s[0x12] = 2;
	g_copy_in(0x1000, s + 0x12, 32);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0xA0000100 + (0x12 << 6), EXI_WRITE, 4);
	WriteMem32(EXI(0, EXI_CR), DMA(EXI_WRITE));
	wait(0);
	WriteMem32(EXI(0, EXI_CSR), 0);
	CHECK(exi_sram()[0x12] == 2);
	CHECK(memcmp(s, exi_sram(), 64) == 0);
	//back to defaults
	exi_sram_defaults(s);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0xA0000100, EXI_WRITE, 4);
	for (u32 i = 0; i < 64; i += 4)
		imm(0, (s[i] << 24) | (s[i + 1] << 16) | (s[i + 2] << 8) | s[i + 3], EXI_WRITE, 4);
	WriteMem32(EXI(0, EXI_CSR), 0);
	CHECK(memcmp(s, exi_sram(), 64) == 0);
	//rom : no rom , zeros (the fonts : t_font)
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x100 << 6, EXI_WRITE, 4);
	CHECK(imm(0, 0xFFFFFFFF, EXI_READ, 4) == 0);
	WriteMem32(EXI(0, EXI_CSR), 0);
}

//the rom from a by dma , n bytes (32 byte multiple) to ram 0x1000
static void rom_dma(u32 a, u32 n)
{
	g_fill(0x1000, 0xEE, n);
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, a << 6, EXI_WRITE, 4);
	WriteMem32(EXI(0, EXI_MAR), 0x1000);
	WriteMem32(EXI(0, EXI_LEN), n);
	WriteMem32(EXI(0, EXI_CR), DMA(EXI_READ));
	wait(0);
	WriteMem32(EXI(0, EXI_CSR), 0);
}

static u32 be32(const u8* p)
{
	return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

//ipl rom fonts : the yay0 blobs at 0x1AFF00 (sjis , room 0x4D000) and 0x1FCF00 (ansi , room 0x3000)
static void t_font()
{
	static const u32 base[2] = { 0x1AFF00, 0x1FCF00 };
	static const u32 room[2] = { 0x4D000, 0x3000 };
	const u8* blob[2] = { iplfont_sjis, iplfont_ansi };
	u32 size[2] = { iplfont_sjis_size, iplfont_ansi_size };
	u8 b[0x100];
	gc_reset(0x80003100);
	for (u32 f = 0; f < 2; f++)
	{
		CHECK(size[f] > 16 && size[f] <= room[f]);
		CHECK(memcmp(blob[f], "Yay0", 4) == 0);
		//decoded : header + width table + 2 bit sheets , 32 byte multiple
		CHECK((be32(blob[f] + 4) & 31) == 0 && be32(blob[f] + 8) < be32(blob[f] + 12) && be32(blob[f] + 12) < size[f]);
		//the start , the sdk reads 0x100 at a time
		rom_dma(base[f], 0x100);
		g_copy_out(b, 0x1000, 0x100);
		CHECK(memcmp(b, blob[f], 0x100) == 0);
		//the last bytes and the zeros after
		u32 a = (size[f] - 0x40) & ~31u;
		rom_dma(base[f] + a, 0x80);
		g_copy_out(b, 0x1000, 0x80);
		u32 bad = 0;
		for (u32 i = 0; i < 0x80; i++)
			bad += b[i] != (a + i < size[f] ? blob[f][a + i] : 0);
		CHECK(bad == 0);
		//immediate , unaligned
		WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
		imm(0, (base[f] + 5) << 6, EXI_WRITE, 4);
		CHECK(imm(0, 0, EXI_READ, 4) == be32(blob[f] + 5));
		WriteMem32(EXI(0, EXI_CSR), 0);
	}
	//--ipl-font-off : zeros
	gc_cfg.ipl_font_off = true;
	rom_dma(base[1], 0x20);
	g_copy_out(b, 0x1000, 0x20);
	u32 nz = 0;
	for (u32 i = 0; i < 0x20; i++)
		nz += b[i] != 0;
	CHECK(nz == 0);
	gc_cfg.ipl_font_off = false;
}

static void t_uart_ad16()
{
	gc_reset(0x80003100);
	exi_con_fn* o = exi_con_out;
	exi_con_out = con_cap;
	ncon = 0;
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0xA0010000, EXI_WRITE, 4);
	imm(0, 0x6869210D, EXI_WRITE, 4);
	imm(0, 0x0A000000, EXI_WRITE, 4);
	WriteMem32(EXI(0, EXI_CSR), 0);
	CHECK(strcmp(con, "hi!\n") == 0);
	//uart status : empty queue
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(1));
	imm(0, 0x20010000, EXI_WRITE, 4);
	CHECK(imm(0, 0xFFFFFFFF, EXI_READ, 1) == 0x00FFFFFF);
	WriteMem32(EXI(0, EXI_CSR), 0);
	exi_con_out = o;
	//ad16 on ch2 dev0 and ch0 dev2 : id , write , read
	for (u32 k = 0; k < 2; k++)
	{
		u32 ch = k ? 0 : 2, cs = k ? CS(2) : CS(0);
		WriteMem32(EXI(ch, EXI_CSR), CLK8 | cs);
		imm(ch, 0, EXI_WRITE, 2);
		CHECK(imm(ch, 0, EXI_READ, 4) == 0x04120000);
		WriteMem32(EXI(ch, EXI_CSR), CLK8);
		WriteMem32(EXI(ch, EXI_CSR), CLK8 | cs);
		imm(ch, 0xA0000000, EXI_WRITE, 1);
		imm(ch, 0xCAFE0000 + k, EXI_WRITE, 4);
		WriteMem32(EXI(ch, EXI_CSR), CLK8);
		WriteMem32(EXI(ch, EXI_CSR), CLK8 | cs);
		imm(ch, 0xA2000000, EXI_WRITE, 1);
		CHECK(imm(ch, 0, EXI_READ, 4) == 0xCAFE0000 + k);
		WriteMem32(EXI(ch, EXI_CSR), 0);
	}
	//memcard slot a : empty , nothing answers
	WriteMem32(EXI(0, EXI_CSR), CLK8 | CS(0));
	imm(0, 0, EXI_WRITE, 2);
	CHECK(imm(0, 0xFFFFFFFF, EXI_READ, 4) == 0);
	WriteMem32(EXI(0, EXI_CSR), 0);
	CHECK(!(ReadMem32(EXI(0, EXI_CSR)) & EXI_CSR_EXT));
	//slot b w/o --usbgecko : empty
	WriteMem32(EXI(1, EXI_CSR), CLK8 | CS(0));
	CHECK(imm(1, 0x90000000, EXI_RDWR, 2) == 0);
	WriteMem32(EXI(1, EXI_CSR), 0);
}

static void t_gecko()
{
	gc_cfg.usbgecko = true;
	gc_reset(0x80003100);
	exi_con_fn* o = exi_con_out;
	exi_con_out = con_cap;
	ncon = 0;
	CHECK(ReadMem32(EXI(1, EXI_CSR)) == EXI_CSR_EXT);
	WriteMem32(EXI(1, EXI_CSR), (5 << EXI_CSR_CLK_SH) | CS(0));
	//identify , rx empty , tx ready , send
	CHECK(imm(1, 0x90000000, EXI_RDWR, 2) == 0x04700000);
	CHECK(imm(1, 0xD0000000, EXI_RDWR, 2) == 0);
	CHECK(imm(1, 0xA0000000, EXI_RDWR, 2) == 0);
	CHECK(imm(1, 0xC0000000, EXI_RDWR, 2) == 0x04000000);
	CHECK(imm(1, 0xB4100000, EXI_RDWR, 2) == 0x04000000);
	CHECK(imm(1, 0xB0A00000, EXI_RDWR, 2) == 0x04000000);
	WriteMem32(EXI(1, EXI_CSR), 0);
	CHECK(strcmp(con, "A\n") == 0);
	exi_con_out = o;
	gc_cfg.usbgecko = false;
}

//the regs repeat every 0x40 (our period , libogc2 only shows +0x80) : its EXI_Sync polls tstart through 0x8C + ch*0x14
static void t_mirror()
{
	gc_reset(0x80003100);
	WriteMem32(EXI(0, EXI_CSR), CS(1));
	CHECK(ReadMem32(EXI(0, EXI_CSR) + 0x40) == ReadMem32(EXI(0, EXI_CSR)));
	WriteMem32(EXI(2, EXI_MAR) + 0x80, 0x00123460);
	CHECK(ReadMem32(EXI(2, EXI_MAR)) == 0x00123460);
	CHECK(ReadMem32(EXI(2, EXI_MAR) + 0x3C0) == 0x00123460);
	//sram read command at 1 mhz , busy seen through the mirror until the bytes are out
	WriteMem32(EXI(0, EXI_DATA), 0x20000100);
	WriteMem32(EXI(0, EXI_CR), IMM(EXI_WRITE, 4));
	CHECK(ReadMem32(EXI(0, EXI_CR) + 0x80) & EXI_CR_TSTART);
	CHECK(wait(0) == exi_xfer_cycles(4, 0));
	CHECK(ReadMem32(EXI(0, EXI_CR) + 0x80) == ReadMem32(EXI(0, EXI_CR)));
	CHECK(!(ReadMem32(EXI(0, EXI_CR) + 0x80) & EXI_CR_TSTART));
	WriteMem32(EXI(0, EXI_CSR) + 0x40, 0);
	CHECK((ReadMem32(EXI(0, EXI_CSR)) & ~EXI_CSR_ROMDIS) == EXI_CSR_TCINT);
}

static int exi_tests()
{
	fails = 0;
	t_timing();
	t_csr();
	t_rtc_irq();
	t_sram();
	t_font();
	t_uart_ad16();
	t_gecko();
	t_mirror();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(exi, exi_tests);
