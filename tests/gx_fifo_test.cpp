//gx cp fifo consumer : partial commands , ring wrap + bounce buffer , draws bigger than the ring ,
//breakpoint (incl a command across it) , read enable / reconfig , bp mask , display lists , unknown opcodes ,
//pe token/finish (+ the finish latency) , back pressure w/ a producer thread , the same results inline and threaded
#include "unit.h"
#include "gx_util.h"
#include "gc/gc.h"
#include "gc/gc_config.h"
#include "gc/gc_context.h"
#include "gc/mem/mem.h"
#include "gc/gx/gx.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/gx_fifo.h"
#include "gc/gx/backend.h"
#include "gc/cp/cp.h"
#include "gc/pi/pi.h"
#include "gc/pe/pe.h"
#include "gc/sched.h"
#include "platform/plat.h"

static int fails;
#define CHECK GXT_CHECK
#define CHECK_EQ GXT_EQ

#define BASE 0x00400000

//a command is only executed whole
static void t_partial(bool inl)
{
	gxt_mode(inl);
	u32 w[16];
	for (u32 i = 0; i < 16; i++)
		w[i] = 0x11110000 + i;
	//69 bytes : 2 bursts are not enough
	gxt_xf(0x20, 16, w);
	gx_sync();
	CHECK_EQ(gxt_cp_dist(), 64);
	CHECK_EQ(gxt_cp_rptr(), BASE);
	CHECK_EQ(gx_stats.xf_words, 0);
	CHECK((gxt_cp_sr() & CP_SR_RD_IDLE) == 0);
	gxt_flush();
	CHECK_EQ(gx_stats.xf_words, 16);
	CHECK_EQ(gx_xf.mem[0x20], 0x11110000);
	CHECK_EQ(gx_xf.mem[0x2F], 0x1111000F);
	CHECK_EQ(gxt_cp_dist(), 0);
	CHECK_EQ(gxt_cp_rptr(), BASE + 96);
	CHECK_EQ(gxt_cp_wptr(), BASE + 96);
	CHECK((gxt_cp_sr() & (CP_SR_RD_IDLE | CP_SR_CMD_IDLE)) == (CP_SR_RD_IDLE | CP_SR_CMD_IDLE));
	//xf regs , an address w/ nothing there
	u32 r[3] = { 7, 8, 9 };
	gxt_xf(0x103F, 1, r);
	gxt_xf(0x0FFF, 2, r);
	gxt_flush();
	CHECK_EQ(gx_xf.reg[0x3F], 7);
	CHECK_EQ(gx_xf.reg[0], 8);
}

//256 byte ring : xf loads across the end through the bounce buffer , vertex runs across it
static void t_wrap(bool inl)
{
	gxt_mode(inl, BASE, 256);
	u32 w[16];
	for (u32 k = 0; k < 40; k++)
	{
		for (u32 i = 0; i < 16; i++)
			w[i] = k * 100 + i;
		gxt_xf((k & 7) * 16, 16, w);
		gxt_bp(BP_TOKEN, k);
	}
	gxt_flush();
	CHECK_EQ(gx_stats.xf_words, 40 * 16);
	CHECK_EQ(gx_stats.bp_writes, 40);
	for (u32 k = 32; k < 40; k++)
		for (u32 i = 0; i < 16; i++)
			CHECK_EQ(gx_xf.mem[(k & 7) * 16 + i], k * 100 + i);
	CHECK_EQ(ReadMem16(0xCC00100E), 39);
	u32 r = gxt_cp_rptr();
	CHECK(r >= BASE && r < BASE + 256 && r == gxt_cp_wptr());
	//vertices : pos f32 xyz direct (12 bytes , 256 isn't a multiple) , a draw 50x the ring
	gxt_cp(CPR_VCD_LO, GX_VA_DIRECT << 9);
	gxt_cp(CPR_VAT_A + 5, 1 | GX_F_F32 << 1);
	CHECK_EQ(gx_stats.draws, 0);
	gxt_draw(GX_PRIM_STRIP, 5, 1000);
	for (u32 i = 0; i < 1000; i++)
	{
		gxt_f32((f32)i);
		gxt_f32(1.0f);
		gxt_f32(-2.5f);
	}
	gxt_bp(BP_TOKEN, 0x777);
	gxt_flush();
	CHECK_EQ(gx_stats.draws, 1);
	CHECK_EQ(gx_stats.vertices, 1000);
	CHECK_EQ(ReadMem16(0xCC00100E), 0x777);
	CHECK_EQ(gxt_cp_dist(), 0);
}

//a draw waiting for vertices keeps the cmd idle bit clear
static void t_draw_pending()
{
	gxt_mode(true);
	gxt_cp(CPR_VCD_LO, GX_VA_DIRECT << 9);
	gxt_cp(CPR_VAT_A, 1 | GX_F_F32 << 1);
	gxt_flush();
	CHECK_EQ(gx_vtx_size(0), 12);
	//header + 29 bytes : one burst , 2 vertices of 3 in it
	gxt_draw(GX_PRIM_TRIS, 0, 3);
	for (u32 i = 0; i < 7; i++)
		gxt_f32(1.0f);
	gxt_u8(0x3F);
	gx_sync();
	CHECK_EQ(gc_ctx()->gp_fill, 0);
	CHECK_EQ(gxt_cp_dist(), 5);
	CHECK_EQ(gx_stats.vertices, 0);
	CHECK((gxt_cp_sr() & (CP_SR_RD_IDLE | CP_SR_CMD_IDLE)) == 0);
	gxt_u8(0x80);
	gxt_u16(0);
	gxt_f32(1.0f);
	gxt_bp(BP_TOKEN, 3);
	gxt_flush();
	CHECK((gxt_cp_sr() & CP_SR_CMD_IDLE) != 0);
	CHECK_EQ(gx_stats.vertices, 3);
	CHECK_EQ(gx_stats.draws, 1);
	CHECK_EQ(ReadMem16(0xCC00100E), 3);
}

//vertex sizes : every attribute kind
static void t_vtx_size()
{
	gxt_mode(true);
	gx_sync();
	//direct pos s16 xy (4) , nrm f32 nbt (36) , clr0 rgba6666 (3) , clr1 rgb888x (4) , tex0-7 u8 s .. f32 st
	gx_cpr.vcd[0] = GX_VA_DIRECT << 9 | GX_VA_DIRECT << 11 | GX_VA_DIRECT << 13 | GX_VA_DIRECT << 15;
	gx_cpr.vcd[1] = 0x5555;
	gx_cpr.vat[1][0] = GX_F_S16 << 1 | 1 << 9 | GX_F_F32 << 10 | GX_C_RGBA6666 << 14 | GX_C_RGB888X << 18 | 1 << 21 | GX_F_F32 << 22;
	gx_cpr.vat[1][1] = GX_F_U8 << 1 | 1 << 9 | GX_F_S16 << 10 | GX_F_U16 << 19 | 1 << 27 | GX_F_S8 << 28;
	gx_cpr.vat[1][2] = 1 << 5 | GX_F_F32 << 6 | GX_F_U8 << 15 | 1 << 23 | GX_F_S16 << 24;
	CHECK_EQ(gx_vtx_size(1), 4 + 36 + 3 + 4 + 8 + 1 + 4 + 2 + 2 + 8 + 1 + 4);
	//matrix indices + indices , nbt index3 w/ index16
	gx_cpr.vcd[0] = 0x1FF | GX_VA_INDEX16 << 9 | GX_VA_INDEX16 << 11 | GX_VA_INDEX8 << 13 | GX_VA_INDEX16 << 15;
	gx_cpr.vcd[1] = 0xFFFF;
	gx_cpr.vat[2][0] = 1 << 9 | 1u << 31;
	CHECK_EQ(gx_vtx_size(2), 9 + 2 + 6 + 1 + 2 + 16);
	//nbt w/o index3 : one index
	gx_cpr.vat[2][0] = 1 << 9;
	CHECK_EQ(gx_vtx_size(2), 9 + 2 + 2 + 1 + 2 + 16);
	CHECK_EQ(vat_tex_shift(gx_cpr.vat[2], 7), 0);
	u32 v[3] = { 0x1F << 25, 0x1F << 22, 0x1Fu << 27 };
	CHECK_EQ(vat_tex_shift(v, 0), 31);
	CHECK_EQ(vat_tex_shift(v, 3), 31);
	CHECK_EQ(vat_tex_shift(v, 7), 31);
	CHECK_EQ(vat_tex_shift(v, 4), 0);
}

//breakpoint : at a command edge , inside a command (it runs , the gp stops after it) , the cp irq
static void t_breakpoint(bool inl)
{
	gxt_mode(inl);
	u32 bp = BASE + 64;
	WriteMem32(0xCC00003C, (bp & 0xFFFF) << 16 | bp >> 16);
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK | CP_CR_BP_EN | CP_CR_BP_INT);
	//12 bp writes (60 bytes) , then one across 64 , then 4 more
	for (u32 i = 1; i <= 12; i++)
		gxt_bp(BP_TOKEN, i);
	gxt_bp(BP_TOKEN, 13);
	for (u32 i = 14; i <= 17; i++)
		gxt_bp(BP_TOKEN, i);
	gxt_flush();
	CHECK_EQ(gx_stats.bp_writes, 13);
	CHECK_EQ(ReadMem16(0xCC00100E), 13);
	CHECK((gxt_cp_sr() & CP_SR_BP) != 0);
	CHECK((gxt_cp_sr() & CP_SR_RD_IDLE) != 0);
	CHECK((pi_irq_active() & PI_INT_CP) == 0);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) != 0);
	CHECK_EQ(gxt_cp_rptr(), BASE + 65);
	//off : runs the rest , line down
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK);
	gxt_flush();
	CHECK_EQ(gx_stats.bp_writes, 17);
	CHECK_EQ(ReadMem16(0xCC00100E), 17);
	CHECK((gxt_cp_sr() & CP_SR_BP) == 0);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) == 0);
	//breakpoint w/o its interrupt enable : sr bit only
	bp = gxt_cp_rptr() + 32 - (gxt_cp_rptr() & 31) + 32;
	WriteMem32(0xCC00003C, (bp & 0xFFFF) << 16 | bp >> 16);
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK | CP_CR_BP_EN);
	for (u32 i = 0; i < 20; i++)
		gxt_bp(BP_TOKEN, 0x100 + i);
	gxt_flush();
	CHECK((gxt_cp_sr() & CP_SR_BP) != 0);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) == 0);
	CHECK(gx_stats.bp_writes < 37);
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK);
	gxt_flush();
	CHECK_EQ(gx_stats.bp_writes, 37);
	//at the read pointer : nothing runs
	bp = gxt_cp_rptr();
	WriteMem32(0xCC00003C, (bp & 0xFFFF) << 16 | bp >> 16);
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK | CP_CR_BP_EN);
	gxt_bp(BP_TOKEN, 1);
	gxt_flush();
	CHECK((gxt_cp_sr() & CP_SR_BP) != 0);
	CHECK_EQ(gx_stats.bp_writes, 37);
	gxt_cp_cr(CP_CR_RD_EN | CP_CR_LINK);
	gxt_flush();
	CHECK_EQ(gx_stats.bp_writes, 38);
}

//read enable off : nothing runs , the bytes wait ; link off : bursts don't reach the cp
static void t_reconfig(bool inl)
{
	gxt_mode(inl);
	gxt_cp_cr(CP_CR_LINK);
	for (u32 i = 0; i < 10; i++)
		gxt_bp(BP_TOKEN, i + 1);
	gxt_flush();
	if (!inl)
		plat_sleep_ms(2);
	gx_sync();
	CHECK_EQ(gx_stats.bp_writes, 0);
	CHECK_EQ(gxt_cp_dist(), 64);
	//sr : read idle (reads off) w/ bytes queued
	CHECK((gxt_cp_sr() & CP_SR_RD_IDLE) != 0);
	gxt_cp_cr(CP_CR_LINK | CP_CR_RD_EN);
	gx_sync();
	CHECK_EQ(gx_stats.bp_writes, 10);
	CHECK_EQ(gxt_cp_dist(), 0);
	//unlinked : the pi wptr moves , the cp's doesn't
	gxt_cp_cr(CP_CR_RD_EN);
	u32 w = gxt_cp_wptr();
	gxt_bp(BP_TOKEN, 99);
	gxt_flush();
	CHECK_EQ(gxt_cp_wptr(), w);
	CHECK_EQ(gxt_cp_dist(), 0);
	CHECK_EQ(ReadMem32(0xCC003014), w + 32);
	//the sdk way to run it : wptr/dist written w/ reads off , then reads on
	gxt_cp_cr(0);
	WriteMem32(0xCC000034, ((w + 32) & 0xFFFF) << 16 | (w + 32) >> 16);
	CHECK_EQ(gxt_cp_dist(), 32);
	gxt_cp_cr(CP_CR_RD_EN);
	gx_sync();
	CHECK_EQ(ReadMem16(0xCC00100E), 99);
	CHECK_EQ(gxt_cp_rptr(), w + 32);
	//a read pointer outside the ring w/ bytes queued : nothing runs , cpu syncs don't wait on it
	gxt_cp_cr(CP_CR_LINK);
	u32 r = BASE - 64;
	WriteMem32(0xCC000038, (r & 0xFFFF) << 16 | r >> 16);
	gxt_cp_cr(CP_CR_LINK | CP_CR_RD_EN);
	gx_sync();
	CHECK_EQ(gxt_cp_rptr(), r);
	CHECK((gxt_cp_sr() & CP_SR_RD_IDLE) == 0);
}

//the pe lines at the pi
static u32 pe_lines()
{
	return ReadMem32(0xCC003000) & (PI_INT_PE_TOKEN | PI_INT_PE_FINISH);
}

//bp mask , pe ops , display lists , unknown opcodes , cp regs
static void t_commands(bool inl)
{
	gxt_mode(inl);
	gc_cfg.pe_finish_delay = 0;
	gxt_bp(BP_GENMODE, 0x123456);
	gxt_bp(BP_MASK, 0x00FF00);
	gxt_bp(BP_GENMODE, 0xABCDEF);
	gxt_bp(BP_ZMODE, 0x000017);
	gxt_flush();
	CHECK_EQ(gx_bp.bp[BP_GENMODE], 0x12CD56);
	CHECK_EQ(gx_bp.bp[BP_ZMODE], 0x17);
	//finish , token int , token : pending shows on the pi lines , the status bits read 0
	const u16 EN = PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN;
	WriteMem16(0xCC00100A, EN | PE_ISR_TOKEN | PE_ISR_FINISH);
	gxt_bp(BP_DRAW_DONE, 2);
	gxt_flush();
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH);
	//0x48 : the interrupt , the token stays what 0x47 wrote (measured)
	gxt_bp(BP_TOKEN, 0x5A5A);
	gxt_bp(BP_TOKEN_INT, 0xBEEF);
	gxt_flush();
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH | PI_INT_PE_TOKEN);
	CHECK_EQ(ReadMem16(0xCC00100A), EN);
	CHECK_EQ(ReadMem16(0xCC00100E), 0x5A5A);
	WriteMem16(0xCC00100A, EN | PE_ISR_TOKEN | PE_ISR_FINISH);
	gxt_bp(BP_TOKEN, 0x1234);
	gxt_flush();
	CHECK_EQ(pe_lines(), 0);
	CHECK_EQ(ReadMem16(0xCC00100E), 0x1234);
	//the bp mask is for the next write only , 0x48 uses it up , a second mask wins (a wii's tokens)
	gxt_bp(BP_MASK, 0x00FF);
	gxt_bp(BP_TOKEN, 0xABCD);
	gxt_bp(BP_TOKEN, 0x5678);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x5678);
	gxt_bp(BP_TOKEN, 0x1234);
	gxt_bp(BP_MASK, 0xFF00);
	gxt_bp(BP_MASK, 0x00FF);
	gxt_bp(BP_TOKEN, 0xABCD);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x12CD);
	gxt_bp(BP_MASK, 0x00FF);
	gxt_bp(BP_TOKEN_INT, 0xABCD);
	gxt_bp(BP_TOKEN, 0xE370);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0xE370);
	WriteMem16(0xCC00100A, EN | PE_ISR_TOKEN | PE_ISR_FINISH);
	WriteMem16(0xCC00100A, 0);
	gc_cfg.pe_finish_delay = PE_FINISH_DELAY;
	//cp regs
	gxt_cp(CPR_VAT_C + 3, 0xC3);
	gxt_cp(CPR_ARRAY_BASE + 7, 0x123460);
	gxt_cp(CPR_ARRAY_STRIDE + 15, 12);
	gxt_cp(CPR_MATIDX_B, 0x5A);
	gxt_flush();
	CHECK_EQ(gx_cpr.vat[3][2], 0xC3);
	CHECK_EQ(gx_cpr.array_base[7], 0x123460);
	CHECK_EQ(gx_cpr.array_stride[15], 12);
	CHECK_EQ(gx_cpr.matidx[1], 0x5A);
	//indexed xf : array 13 , element 3 , 5 words to 0x400
	for (u32 i = 0; i < 5; i++)
		g_w32(0x500000 + 3 * 40 + i * 4, 0xA0 + i);
	gxt_cp(CPR_ARRAY_BASE + 13, 0x500000);
	gxt_cp(CPR_ARRAY_STRIDE + 13, 40);
	gxt_u8(GXC_LOAD_INDX_B);
	gxt_u32(3 << 16 | 4 << 12 | 0x400);
	gxt_flush();
	CHECK_EQ(gx_xf.mem[0x400], 0xA0);
	CHECK_EQ(gx_xf.mem[0x404], 0xA4);
	//dl : bp writes + a draw , a nested call (dropped) , then the fifo again
	u32 dl = 0x480000, dl2 = 0x480100;
	u32 o = 0;
	auto db = [&](u32 pa, u8 v) { g_w8(pa + o++, v); };
	auto dw = [&](u32 pa, u32 v) { for (u32 i = 0; i < 4; i++) db(pa, (u8)(v >> (24 - i * 8))); };
	o = 0;
	db(dl2, GXC_LOAD_BP);
	dw(dl2, BP_TOKEN << 24 | 0x5555);
	while (o < 32)
		db(dl2, 0);
	o = 0;
	db(dl, GXC_LOAD_BP);
	dw(dl, BP_TOKEN << 24 | 0x4444);
	db(dl, GXC_CALL_DL);
	dw(dl, dl2);
	dw(dl, 32);
	db(dl, GXC_LOAD_CP);
	db(dl, CPR_VCD_LO);
	dw(dl, 0);
	db(dl, GXC_DRAW | GX_PRIM_POINTS << 3);
	db(dl, 0);
	db(dl, 7);
	while (o < 64)
		db(dl, 0);
	u32 d0 = gx_stats.draws, c0 = gx_stats.dl_calls;
	gxt_u8(GXC_CALL_DL);
	gxt_u32(dl);
	gxt_u32(64);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x4444);
	CHECK_EQ(gx_stats.draws, d0 + 1);
	CHECK_EQ(gx_stats.dl_calls, c0 + 1);
	//a dl cut inside a command : dropped from there , an empty one
	u32 dl3 = 0x480200;
	o = 0;
	while (o < 25)
		db(dl3, 0);
	db(dl3, GXC_LOAD_BP);
	dw(dl3, BP_TOKEN << 24 | 0x6666);
	db(dl3, GXC_LOAD_BP);
	dw(dl3, BP_TOKEN << 24 | 0x7777);
	gxt_u8(GXC_CALL_DL);
	gxt_u32(dl3);
	gxt_u32(32);
	gxt_u8(GXC_CALL_DL);
	gxt_u32(dl2);
	gxt_u32(0);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x6666);
	CHECK_EQ(gx_stats.dl_calls, c0 + 3);
	//unknown opcodes are skipped a byte at a time
	gxt_u8(0x01);
	gxt_u8(0xC0);
	gxt_u8(0x77);
	gxt_bp(BP_TOKEN, 0x99);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x99);
}

//threaded : a second thread produces like the cpu (the test thread is the cpu here) w/ the ring
//much smaller than the stream , back pressure must keep every command intact
static void t_stress()
{
	gxt_mode(false, BASE, 1024);
	const u32 n = 100000;
	for (u32 i = 0; i < n; i++)
	{
		if (i % 97 == 0)
		{
			u32 w[16];
			for (u32 j = 0; j < 16; j++)
				w[j] = i + j;
			gxt_xf(0x100 + (i % 7) * 16, 16, w);
		}
		gxt_bp(BP_TOKEN, i & 0xFFFF);
		gxt_bp(0xF0, i & 0xFFFFFF);
	}
	gxt_flush();
	CHECK_EQ(gx_stats.bp_writes, 2 * n);
	CHECK_EQ(gx_stats.xf_words, ((n + 96) / 97) * 16);
	CHECK_EQ(gx_bp.bp[0xF0], (n - 1) & 0xFFFFFF);
	CHECK_EQ(ReadMem16(0xCC00100E), (n - 1) & 0xFFFF);
	CHECK_EQ(gxt_cp_dist(), 0);
	u32 last = ((n - 1) / 97) * 97;
	CHECK_EQ(gx_xf.mem[0x100 + (last % 7) * 16], last);
}

//--gx-watermarks : sr overflow/underflow levels against hi/lo , the cp irq w/ their cr enables
static void t_watermarks()
{
	gc_cfg.gx_watermarks = true;
	gxt_mode(true);
	WriteMem32(0xCC000028, 1024 << 16);
	WriteMem32(0xCC00002C, 256 << 16);
	gxt_cp_cr(CP_CR_LINK | CP_CR_OVF_INT);
	for (u32 i = 0; i < 300; i++)
		gxt_bp(BP_TOKEN, i);
	gxt_flush();
	CHECK(gxt_cp_dist() > 1024);
	CHECK((gxt_cp_sr() & (CP_SR_OVF | CP_SR_UNF)) == CP_SR_OVF);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) != 0);
	//reads on : drained below lo
	gxt_cp_cr(CP_CR_LINK | CP_CR_RD_EN | CP_CR_UNF_INT);
	gxt_flush();
	CHECK_EQ(gxt_cp_dist(), 0);
	CHECK((gxt_cp_sr() & (CP_SR_OVF | CP_SR_UNF)) == CP_SR_UNF);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) != 0);
	WriteMem16(0xCC000004, CP_SR_UNF);
	CHECK((gxt_cp_sr() & CP_SR_UNF) == 0);
	CHECK((ReadMem32(0xCC003000) & PI_INT_CP) == 0);
	gc_cfg.gx_watermarks = false;
}

//efb aperture : peek/poke reach the backend , byte lanes
static void t_efb()
{
	gxt_mode(false);
	//rgb8 efb (reset) , pe alpha read 0 : alpha reads 0x00
	WriteMem32(0xC8000000 | 5 << 2 | 7 << 12, 0x00223344);
	CHECK_EQ(ReadMem32(0xC8000000 | 5 << 2 | 7 << 12), 0x00223344);
	CHECK_EQ(ReadMem16(0xC8000002 | 5 << 2 | 7 << 12), 0x3344);
	CHECK_EQ(ReadMem8(0xC8000001 | 5 << 2 | 7 << 12), 0x22);
	WriteMem8(0xC8000003 | 5 << 2 | 7 << 12, 0xAA);
	CHECK_EQ(ReadMem32(0x08000000 | 5 << 2 | 7 << 12), 0x002233AA);
	//z is its own buffer , it reads 0x3F800000 | z >> 1 , raw w/ pe 0x08 bit 2 (measured) , pe 0x08 keeps 3 bits
	WriteMem32(0xC8400000 | 5 << 2 | 7 << 12, 0x00ABCDEF);
	CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), 0x3FD5E6F7);
	WriteMem16(0xCC001008, 0xFFFC);
	CHECK_EQ(ReadMem16(0xCC001008), 4);
	CHECK_EQ(ReadMem32(0xC8400000 | 5 << 2 | 7 << 12), 0x00ABCDEF);
	WriteMem16(0xCC001008, 0);
	CHECK_EQ(ReadMem32(0xC8000000 | 5 << 2 | 7 << 12), 0x002233AA);
	//the other config regs keep 5 , 16 , 9 , 11 bits
	const u16 msk[4] = { 0x1F, 0xFFFF, 0x1FF, 0x7FF };
	for (u32 i = 0; i < 4; i++)
	{
		WriteMem16(0xCC001000 + i * 2, 0xFFFF);
		CHECK_EQ(ReadMem16(0xCC001000 + i * 2), msk[i]);
		WriteMem16(0xCC001000 + i * 2, 0);
	}
}

//efb peek w/o a draw done : the triangles still batched reach the backend first , a poke lands after them
static u32 seen_tris;
static u32 cnt_peek(u32 x, u32 y, bool z)
{
	return seen_tris;
}
static void cnt_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	seen_tris += n;
}
static void cnt_poke(u32 x, u32 y, bool z, u32 v)
{
	seen_tris = v;
}
static void xf_f(u32 addr, u32 n, const f32* v)
{
	u32 w[16];
	memcpy(w, v, n * 4);
	gxt_xf(addr, n, w);
}
static void t_peek_flush(bool inl)
{
	gxt_mode(inl);
	gxt_cp(CPR_VCD_LO, GX_VA_DIRECT << 9);
	gxt_cp(CPR_VCD_HI, 0);
	gxt_cp(CPR_VAT_A, 1 | GX_F_F32 << 1);
	const f32 vp[6] = { 320, -240, 16777215.0f, 662, 582, 16777215.0f };
	const f32 pj[6] = { 1, 0, 1, 0, 1, -0.5f };
	const f32 mt[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
	xf_f(XF_VIEWPORT, 6, vp);
	xf_f(XF_PROJ, 6, pj);
	xf_f(0, 12, mt);
	u32 w[1] = { 1 };
	gxt_xf(XF_PROJ_TYPE, 1, w);
	gxt_xf(XF_NUM_COLORS, 1, w);
	w[0] = 0;
	gxt_xf(XF_MATIDX_A, 1, w);
	gxt_xf(XF_NUM_TEXGENS, 1, w);
	gxt_bp(BP_GENMODE, 0);
	gxt_flush();
	gx_backend cnt = *gx_be, *old = gx_be;
	cnt.draw = cnt_draw;
	cnt.peek = cnt_peek;
	cnt.poke = cnt_poke;
	gx_be = &cnt;
	seen_tris = 0;
	gxt_draw(GX_PRIM_TRIS, 0, 3);
	const f32 v[9] = { 0, 0, 0, 0.5f, 0, 0, 0.5f, 0.5f, 0 };
	for (u32 i = 0; i < 9; i++)
		gxt_f32(v[i]);
	//to the burst edge , no gx_sync
	while (gc_ctx()->gp_fill)
		gxt_u8(GXC_NOP);
	CHECK_EQ(ReadMem32(0xC8000000 | 10 << 2 | 10 << 12), 1);
	gxt_draw(GX_PRIM_TRIS, 0, 3);
	for (u32 i = 0; i < 9; i++)
		gxt_f32(v[i]);
	while (gc_ctx()->gp_fill)
		gxt_u8(GXC_NOP);
	WriteMem32(0xC8000000, 100);
	CHECK_EQ(seen_tris, 100);
	gxt_flush();
	CHECK_EQ(seen_tris, 100);
	gx_be = old;
}

//pi fifo reset (the sdk's abort frame) w/ a draw waiting for vertices : dropped , the gp starts at a
//command again after the fifo is set up anew ; the gp reset's pe side as a wii showed it
static void t_abort(bool inl)
{
	gxt_mode(inl);
	gxt_bp(BP_BBOX0, 0x3FF);
	gxt_bp(BP_TEV_REG_LO, 0x123);
	gxt_flush();
	gxt_cp(CPR_VCD_LO, GX_VA_DIRECT << 9);
	gxt_cp(CPR_VAT_A, 1 | GX_F_F32 << 1);
	gxt_draw(GX_PRIM_TRIS, 0, 3);
	for (u32 i = 0; i < 3; i++)
		gxt_f32(1.0f);
	gxt_flush();
	CHECK(gx_cp_draw_pending());
	CHECK((gxt_cp_sr() & CP_SR_CMD_IDLE) == 0);
	WriteMem16(0xCC001000, 0x15);
	WriteMem32(0xC8000000 | 3 << 2 | 2 << 12, 0x00ABCDEF);
	WriteMem32(0xC8400000 | 3 << 2 | 2 << 12, 0x00654321);
	WriteMem32(0xCC003018, 1);
	WriteMem32(0xCC003018, 0);
	CHECK(!gx_cp_draw_pending());
	//the gp reset (a wii) : token 0 , bounding box 0x3FE / 0 , cp 0x10-0x16 read 0
	CHECK_EQ(ReadMem16(0xCC00100E), 0);
	CHECK_EQ(ReadMem16(0xCC001010), 0x3FE);
	CHECK_EQ(ReadMem16(0xCC001012), 0);
	CHECK_EQ(ReadMem16(0xCC001014), 0x3FE);
	CHECK_EQ(ReadMem16(0xCC001016), 0);
	CHECK_EQ(ReadMem16(0xCC000010), 0);
	//kept : pe cfg , tev regs , the efb
	CHECK_EQ(ReadMem16(0xCC001000), 0x15);
	CHECK_EQ(gx_bp.tevreg[0][0], 0x123);
	CHECK_EQ(ReadMem32(0xC8000000 | 3 << 2 | 2 << 12) & 0xFFFFFF, 0xABCDEF);
	WriteMem16(0xCC001008, 4);
	CHECK_EQ(ReadMem32(0xC8400000 | 3 << 2 | 2 << 12), 0x654321);
	WriteMem16(0xCC001008, 0);
	WriteMem16(0xCC001000, 0);
	gxt_fifo(BASE, 0x10000);
	gxt_bp(BP_TOKEN_INT, 0x4343);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0);
	gxt_bp(BP_BBOX0, 0x3FF);
	gxt_bp(BP_TOKEN, 0x4242);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100E), 0x4242);
	CHECK_EQ(ReadMem16(0xCC001010), 0x3FF);
	CHECK_EQ(ReadMem16(0xCC001012), 0);
	CHECK_EQ(gx_stats.vertices, 0);
	CHECK((gxt_cp_sr() & CP_SR_CMD_IDLE) != 0);
}

//cpu time on by n cycles , the events due on the way run
static void run(u64 n)
{
	u64 t = sched_now() + n;
	while (sched_next <= t)
	{
		if (sched_next > sched_cyc)
			sched_cyc = sched_next;
		sched_run_due();
	}
	sched_cyc = t;
	sched_run_due();
}

//pe finish latency : a draw done shows up pe_finish_delay cycles after the cpu synced w/ it , a token has none
static void t_finish_delay(bool inl)
{
	const u32 D = 1000;
	const u16 EN = PE_ISR_TOKEN_EN | PE_ISR_FINISH_EN;
	gxt_mode(inl);
	gc_cfg.pe_finish_delay = D;
	WriteMem16(0xCC00100A, EN);
	WriteMem32(0xCC003004, PI_INT_PE_TOKEN | PI_INT_PE_FINISH);
	gxt_bp(BP_TOKEN_INT, 1);
	gxt_bp(BP_DRAW_DONE, 2);
	gxt_flush();
	CHECK_EQ(ReadMem16(0xCC00100A), EN);
	CHECK_EQ(pi_irq_active(), PI_INT_PE_TOKEN);
	WriteMem16(0xCC00100A, ReadMem16(0xCC00100A) | PE_ISR_TOKEN);
	CHECK_EQ(pi_irq_active(), 0);
	run(D - 1);
	CHECK_EQ(pe_lines(), 0);
	run(1);
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH);
	CHECK_EQ(pi_irq_active(), PI_INT_PE_FINISH);
	WriteMem16(0xCC00100A, EN | PE_ISR_FINISH);
	CHECK_EQ(pi_irq_active(), 0);
	//two in flight : each at its own time , the ack of the first doesn't eat the second
	gxt_bp(BP_DRAW_DONE, 3);
	gxt_flush();
	run(D / 2);
	gxt_bp(BP_DRAW_DONE, 4);
	gxt_flush();
	CHECK_EQ(pe_lines(), 0);
	run(D / 2);
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH);
	WriteMem16(0xCC00100A, EN | PE_ISR_FINISH);
	run(D / 2 - 1);
	CHECK_EQ(pe_lines(), 0);
	run(1);
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH);
	WriteMem16(0xCC00100A, EN | PE_ISR_FINISH);
	run(4 * D);
	CHECK_EQ(pe_lines(), 0);
	//0 : at the sync
	gc_cfg.pe_finish_delay = 0;
	gxt_bp(BP_DRAW_DONE, 5);
	gxt_flush();
	CHECK_EQ(pe_lines(), PI_INT_PE_FINISH);
	WriteMem32(0xCC003004, 0);
	gc_cfg.pe_finish_delay = PE_FINISH_DELAY;
}

static int gx_fifo_tests()
{
	fails = 0;
	for (u32 m = 0; m < 2; m++)
	{
		bool inl = m == 0;
		t_partial(inl);
		t_wrap(inl);
		t_breakpoint(inl);
		t_reconfig(inl);
		t_commands(inl);
		t_finish_delay(inl);
		t_peek_flush(inl);
		t_abort(inl);
	}
	t_draw_pending();
	t_vtx_size();
	t_stress();
	t_watermarks();
	t_efb();
	gc_cfg.gx_inline = false;
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(gx_fifo, gx_fifo_tests);
