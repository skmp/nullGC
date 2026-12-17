//paired singles : gqr quantize/dequantize , psq_* handlers , gating , ps arithmetic edge cases
#include "unit.h"
#include "gc/gc.h"
#include "gc/gekko/cpu_ops_ps.h"
#include "gc/mem/gpipe.h"
#include <cmath>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

#define GQR_V(lt, ls, st, ss) (((u32)(ls) & 0x3F) << 24 | (lt) << 16 | ((u32)(ss) & 0x3F) << 8 | (st))

static f64 qnan()
{
	return bits_f64(0x7FF8000000000000ull);
}

static void t_dequant()
{
	CHECK(bits_f64(psq_dequant(200, GQR_T_U8, 0)) == 200.0);
	CHECK(bits_f64(psq_dequant(0x80, GQR_T_S8, 0)) == -128.0);
	CHECK(bits_f64(psq_dequant(0x80, GQR_T_U8, 0)) == 128.0);
	CHECK(bits_f64(psq_dequant(0x8000, GQR_T_S16, 1)) == -16384.0);
	CHECK(bits_f64(psq_dequant(0xFFFF, GQR_T_U16, 0)) == 65535.0);
	//scale is 6 bit signed , -32 multiplies by 2^32 on load
	CHECK(bits_f64(psq_dequant(1, GQR_T_U8, 0x20)) == 4294967296.0);
	CHECK(bits_f64(psq_dequant(1, GQR_T_U8, 31)) == ldexp(1.0, -31));
	CHECK(bits_f64(psq_dequant(3, GQR_T_S16, 0x3F)) == 6.0);
	//f32 ignores the scale , exact conversion
	CHECK(bits_f64(psq_dequant(0x3F800000, GQR_T_F32, 5)) == 1.0);
	CHECK(psq_dequant(0x7F812345, GQR_T_F32, 0) == f32_to_f64_bits(0x7F812345));
	//reserved types load as f32
	CHECK(bits_f64(psq_dequant(0x40000000, 1, 3)) == 2.0);
}

static void t_quant()
{
	//rounds toward zero
	CHECK(psq_quant(f64_bits(1.9), GQR_T_U8, 0, 0) == 1);
	CHECK(psq_quant(f64_bits(-1.9), GQR_T_S8, 0, 0) == 0xFF);
	CHECK(psq_quant(f64_bits(-0.5), GQR_T_U8, 0, 0) == 0);
	CHECK(psq_quant(f64_bits(2.5), GQR_T_S16, 1, 0) == 5);
	CHECK(psq_quant(f64_bits(255.9), GQR_T_U8, 0, 0) == 255);
	//saturation
	CHECK(psq_quant(f64_bits(256.0), GQR_T_U8, 0, 0) == 255);
	CHECK(psq_quant(f64_bits(-1.0), GQR_T_U16, 0, 0) == 0);
	CHECK(psq_quant(f64_bits(-129.0), GQR_T_S8, 0, 0) == 0x80);
	CHECK(psq_quant(f64_bits(127.99), GQR_T_S8, 0, 0) == 0x7F);
	CHECK(psq_quant(f64_bits(1e30), GQR_T_S16, 0, 0) == 0x7FFF);
	CHECK(psq_quant(f64_bits(-1e30), GQR_T_S16, 0, 0) == 0x8000);
	CHECK(psq_quant(f64_bits(INFINITY), GQR_T_U16, 0, 0) == 0xFFFF);
	CHECK(psq_quant(f64_bits(-INFINITY), GQR_T_U16, 0, 0) == 0);
	//nan saturates by sign
	CHECK(psq_quant(0x7FF8000000000000ull, GQR_T_U8, 0, 0) == 255);
	CHECK(psq_quant(0xFFF8000000000000ull, GQR_T_S16, 0, 0) == 0x8000);
	//scale , store multiplies by 2^scale
	CHECK(psq_quant(f64_bits(1.0), GQR_T_U16, 8, 0) == 256);
	CHECK(psq_quant(f64_bits(100.0), GQR_T_S16, 0x3F, 0) == 50);
	CHECK(psq_quant(f64_bits(-100.0), GQR_T_S16, 0x3F, 0) == 0xFFCE);
	CHECK(psq_quant(f64_bits(1.0), GQR_T_U8, 0x20, 0) == 0);
	//f32 , stfs conversion
	CHECK(psq_quant(f64_bits(1.5), GQR_T_F32, 7, 0) == 0x3FC00000);
	CHECK(psq_quant(0x3FF0000020000000ull, GQR_T_F32, 0, 0) == 0x3F800001);
}

//op encodings
static u32 op_psq_l(u32 rt, u32 ra_, u32 w, u32 i, s32 o)
{
	return 0xE0000000 | rt << 21 | ra_ << 16 | w << 15 | i << 12 | ((u32)o & 0xFFF);
}
static u32 op_psq_st(u32 rt, u32 ra_, u32 w, u32 i, s32 o)
{
	return 0xF0000000 | rt << 21 | ra_ << 16 | w << 15 | i << 12 | ((u32)o & 0xFFF);
}
static u32 op_psq_lux(u32 rt, u32 ra_, u32 rb_, u32 w, u32 i)
{
	return 0x1000004C | rt << 21 | ra_ << 16 | rb_ << 11 | w << 10 | i << 7;
}
static u32 op_ps(u32 xo, u32 rt, u32 fa, u32 fb, u32 fc, u32 rc)
{
	return 0x10000000 | rt << 21 | fa << 16 | fb << 11 | fc << 6 | xo << 1 | rc;
}

static void at(u32 p)
{
	pc = p;
	npc = p + 4;
}

static void t_handlers()
{
	gc_reset(0x80003100);
	HID2 = HID2_PSE | HID2_LSQE | HID2_WPE;
	msr |= MSR_FP;
	GQR(0) = 0;
	GQR(1) = GQR_V(GQR_T_U16, 0, GQR_T_S16, 0);
	GQR(2) = GQR_V(GQR_T_S8, 2, GQR_T_U8, 0x3E);
	const u32 m = 0x80100000;
	WriteMem32(m, 0x12348000);
	WriteMem32(m + 4, 0x3F800000);
	WriteMem32(m + 8, 0xC0000000);
	gpr[3] = m;

	//u16 pair , ps0 from the lower address
	at(0x80003100);
	cpu_opcode_psq_l(op_psq_l(1, 3, 0, 1, 0));
	CHECK(fpr[1].ps0 == 4660.0 && fpr[1].ps1 == 32768.0);
	CHECK(npc == 0x80003104);
	//f32 pair
	cpu_opcode_psq_l(op_psq_l(2, 3, 0, 0, 4));
	CHECK(fpr[2].ps0 == 1.0 && fpr[2].ps1 == -2.0);
	//s8 * 2^-2 , w=1
	cpu_opcode_psq_l(op_psq_l(4, 3, 1, 2, 2));
	CHECK(fpr[4].ps0 == -32.0 && fpr[4].ps1 == 1.0);
	//s16 store pair
	fpr[5].ps0 = -3.0;
	fpr[5].ps1 = 40000.0;
	cpu_opcode_psq_st(op_psq_st(5, 3, 0, 1, 16));
	CHECK(ReadMem32(m + 16) == 0xFFFD7FFF);
	//u8 * 2^-2 , w=1 , the next byte stays
	WriteMem32(m + 20, 0xAAAAAAAA);
	fpr[5].ps0 = 64.0;
	cpu_opcode_psq_st(op_psq_st(5, 3, 1, 2, 21));
	CHECK(ReadMem32(m + 20) == 0xAA10AAAA);
	//f32 pair , one 64 bit store
	cpu_opcode_psq_st(op_psq_st(2, 3, 0, 0, 24));
	CHECK(ReadMem32(m + 24) == 0x3F800000 && ReadMem32(m + 28) == 0xC0000000);
	//lux updates ra
	gpr[4] = m;
	gpr[5] = 4;
	cpu_opcode_psq_lux(op_psq_lux(6, 4, 5, 0, 0));
	CHECK(gpr[4] == m + 4 && fpr[6].ps0 == 1.0 && fpr[6].ps1 == -2.0);

	//an snan survives load , merge , store (raw bits , x87 hosts too)
	WriteMem32(m + 32, 0x7F812345);
	cpu_opcode_psq_l(op_psq_l(9, 3, 1, 0, 32));
	CHECK(ps0_raw(9) == f32_to_f64_bits(0x7F812345) && fpr[9].ps1 == 1.0);
	cpu_opcode_ps_merge00(op_ps(528, 10, 9, 9, 0, 0));
	cpu_opcode_ps_neg(op_ps(40, 10, 0, 10, 0, 0));
	cpu_opcode_psq_st(op_psq_st(10, 3, 0, 0, 40));
	CHECK(ReadMem32(m + 40) == 0xFF812345 && ReadMem32(m + 44) == 0xFF812345);
	//gather pipe gets the pair whole
	gp_reset();
	WPAR = GP_ADDR;
	gpr[7] = 0xCC008000;
	u32 f0 = gc_ctx()->gp_fill;
	cpu_opcode_psq_st(op_psq_st(2, 7, 0, 0, 0));
	CHECK(gc_ctx()->gp_fill == f0 + 8);
	if (gc_ctx()->gp_fill == f0 + 8)
	{
		u64 v;
		memcpy(&v, gp_ptr(gc_ctx(), f0, 8), 8);
		CHECK(v == 0x3F800000C0000000ull);
	}
	cpu_opcode_psq_st(op_psq_st(1, 7, 0, 1, 0));
	CHECK(gc_ctx()->gp_fill == f0 + 12);
	gp_reset();

	//pse=0 -> program (illegal) , nothing written
	fpr[8].ps0 = 7.0;
	HID2 = HID2_LSQE;
	at(0x80003200);
	cpu_opcode_psq_l(op_psq_l(8, 3, 0, 1, 0));
	CHECK(npc == 0x700 && SRR0 == 0x80003200 && (SRR1 & SRR1_PROG_ILL));
	CHECK(fpr[8].ps0 == 7.0);
	msr = SRR1 & 0xFFFF;
	at(0x80003200);
	cpu_opcode_ps_add(op_ps(21, 8, 1, 1, 0, 0));
	CHECK(npc == 0x700 && fpr[8].ps0 == 7.0);
	msr = SRR1 & 0xFFFF;
	//lsqe=0 -> psq_l illegal , psq_lux fine
	HID2 = HID2_PSE;
	at(0x80003300);
	cpu_opcode_psq_l(op_psq_l(8, 3, 0, 1, 0));
	CHECK(npc == 0x700 && fpr[8].ps0 == 7.0);
	msr = SRR1 & 0xFFFF;
	at(0x80003300);
	gpr[4] = m;
	cpu_opcode_psq_lux(op_psq_lux(8, 4, 5, 0, 0));
	CHECK(npc == 0x80003304 && fpr[8].ps0 == 1.0);
	//msr[fp]=0 -> fp unavailable
	HID2 = HID2_PSE | HID2_LSQE;
	msr &= ~MSR_FP;
	at(0x80003400);
	cpu_opcode_ps_add(op_ps(21, 8, 1, 1, 0, 0));
	CHECK(npc == 0x800 && SRR0 == 0x80003400 && fpr[8].ps0 == 1.0);
	msr = (SRR1 & 0xFFFF) | MSR_FP;
}

static void t_arith()
{
	gc_reset(0x80003100);
	HID2 = HID2_PSE | HID2_LSQE;
	msr |= MSR_FP;
	fpscr_write(0);
	at(0x80003100);

	//single rounding per lane
	fpr[1].ps0 = 1.0;
	fpr[1].ps1 = 1.0;
	fpr[2].ps0 = ldexp(1.0, -24) + ldexp(1.0, -30);
	fpr[2].ps1 = ldexp(1.0, -24);
	cpu_opcode_ps_add(op_ps(21, 3, 1, 2, 0, 0));
	CHECK(fpr[3].ps0 == 1.0 + ldexp(1.0, -23) && fpr[3].ps1 == 1.0);
	//fi/fr/xx from ps0 , rounded up
	CHECK(fpscr == (FPSCR_FX | FPSCR_XX | FPSCR_FI | FPSCR_FR | 0x4000));
	//an exact ps op clears fi/fr (xx , fx are sticky)
	cpu_opcode_ps_add(op_ps(21, 3, 1, 1, 0, 0));
	CHECK(fpr[3].ps0 == 2.0 && fpscr == (FPSCR_FX | FPSCR_XX | 0x4000));
	//rounded down
	fpscr_write(0);
	fpr[2].ps0 = ldexp(1.0, -24) - ldexp(1.0, -30);
	cpu_opcode_ps_add(op_ps(21, 3, 1, 2, 0, 0));
	CHECK(fpr[3].ps0 == 1.0 && fpscr == (FPSCR_FX | FPSCR_XX | FPSCR_FI | 0x4000));
	//the double sum rounds to the single result , still inexact
	fpscr_write(0);
	fpr[2].ps0 = ldexp(1.0, -60);
	cpu_opcode_ps_add(op_ps(21, 3, 1, 2, 0, 0));
	CHECK(fpr[3].ps0 == 1.0 && fpscr == (FPSCR_FX | FPSCR_XX | FPSCR_FI | 0x4000));
	//exact w/ an inexact ps1 lane : fi/fr/xx are or'ed over the lanes (wii)
	fpscr_write(0);
	fpr[2].ps0 = 1.0;
	fpr[2].ps1 = ldexp(1.0, -30);
	cpu_opcode_ps_add(op_ps(21, 3, 1, 2, 0, 0));
	CHECK(fpr[3].ps0 == 2.0 && fpr[3].ps1 == 1.0 && fpscr == (FPSCR_FX | FPSCR_XX | FPSCR_FI | 0x4000));
	//fused madd , exact and inexact
	fpscr_write(0);
	fpr[2].ps0 = 3.0;
	fpr[2].ps1 = 3.0;
	cpu_opcode_ps_madd(op_ps(29, 3, 2, 1, 2, 0));
	CHECK(fpr[3].ps0 == 10.0 && fpscr == 0x4000);
	fpr[2].ps0 = 1.0 + ldexp(1.0, -23);
	cpu_opcode_ps_madd(op_ps(29, 3, 2, 1, 2, 0));
	CHECK(fpr[3].ps0 == 2.0 + ldexp(1.0, -22) && fpscr == (FPSCR_FX | FPSCR_XX | FPSCR_FI | 0x4000));
	fpscr_write(0);
	fpr[2].ps0 = 1.0;
	fpr[2].ps1 = 1.0;
	//sum1 : d0 = c0 , d1 = a0 + b1 , d aliasing a
	fpr[4].ps0 = 5.0;
	fpr[4].ps1 = 6.0;
	fpr[5].ps0 = 2.0;
	fpr[5].ps1 = 3.0;
	cpu_opcode_ps_sum1(op_ps(11, 4, 4, 5, 5, 0));
	CHECK(fpr[4].ps0 == 2.0 && fpr[4].ps1 == 8.0);

	//inf - inf , default qnan (positive on every host)
	fpr[6].ps0 = INFINITY;
	fpr[6].ps1 = -INFINITY;
	cpu_opcode_ps_sub(op_ps(20, 7, 6, 6, 0, 1));
	CHECK(fpr_ps0_bits(7) == 0x7FF8000000000000ull && fpr_ps1_bits(7) == 0x7FF8000000000000ull);
	CHECK(fpscr == (FPSCR_FX | FPSCR_VX | FPSCR_VXISI | 0x11000));
	CHECK(cr_get_field(1) == 0xA);
	//0 * inf in a madd -> vximz , nmadd doesn't negate the nan
	fpscr_write(0);
	fpr[8].ps0 = 0.0;
	fpr[8].ps1 = 2.0;
	cpu_opcode_ps_nmadd(op_ps(31, 9, 8, 1, 6, 0));
	CHECK(fpr_ps0_bits(9) == 0x7FF8000000000000ull && fpr[9].ps1 == INFINITY);
	CHECK(fpscr & FPSCR_VXIMZ);
	//inf * 0 + qnan : the nan propagates , vximz is still raised (as fmadd)
	fpscr_write(0);
	fpr[18].ps0 = qnan();
	fpr[18].ps1 = 1.0;
	cpu_opcode_ps_madd(op_ps(29, 9, 8, 18, 6, 0));
	CHECK(fpr_ps0_bits(9) == 0x7FF8000000000000ull && fpr[9].ps1 == -INFINITY);
	CHECK(fpscr == (FPSCR_FX | FPSCR_VX | FPSCR_VXIMZ | 0x11000));
	//madds0 , both lanes see c0 = inf , lane 1 is 2 * inf - inf -> vxisi too
	fpscr_write(0);
	fpr[19].ps0 = INFINITY;
	fpr[19].ps1 = -INFINITY;
	fpr[20].ps0 = 0.0;
	fpr[20].ps1 = 2.0;
	cpu_opcode_ps_madds0(op_ps(14, 9, 20, 19, 19, 0));
	CHECK(fpr_ps0_bits(9) == 0x7FF8000000000000ull && fpr_ps1_bits(9) == 0x7FF8000000000000ull);
	CHECK(fpscr == (FPSCR_FX | FPSCR_VX | FPSCR_VXIMZ | FPSCR_VXISI | 0x11000));
	//ve : frD stays
	fpscr_write(FPSCR_VE);
	fpr[9].ps0 = 5.0;
	fpr[9].ps1 = 5.0;
	cpu_opcode_ps_madd(op_ps(29, 9, 8, 18, 6, 0));
	CHECK(fpr[9].ps0 == 5.0 && fpr[9].ps1 == 5.0 && (fpscr & FPSCR_VXIMZ) && (fpscr & FPSCR_FEX));
	//ve enabled , frD untouched , fex
	fpscr_write(FPSCR_VE);
	fpr[10].ps0 = 1.0;
	fpr[10].ps1 = 1.0;
	cpu_opcode_ps_sub(op_ps(20, 10, 6, 6, 0, 0));
	CHECK(fpr[10].ps0 == 1.0 && fpr[10].ps1 == 1.0);
	CHECK(fpscr & FPSCR_FEX);
	fpscr_write(0);
	//div by zero , zx , inf
	fpr[11].ps0 = 0.0;
	fpr[11].ps1 = 4.0;
	cpu_opcode_ps_div(op_ps(18, 12, 1, 11, 0, 0));
	CHECK(fpr[12].ps0 == INFINITY && fpr[12].ps1 == 0.25 && (fpscr & FPSCR_ZX));
	fpscr_write(0);
	//single denormal result classifies as denormal
	fpr[13].ps0 = ldexp(1.0, -100);
	fpr[13].ps1 = 1.0;
	cpu_opcode_ps_mul(op_ps(25, 14, 13, 0, 13, 0));
	//2^-200 underflows to +0 in single
	CHECK(fpr_ps0_bits(14) == 0);
	CHECK(((fpscr >> 12) & 0x1F) == 0x2);
	fpr[13].ps0 = ldexp(1.0, -70);
	cpu_opcode_ps_mul(op_ps(25, 14, 13, 0, 13, 0));
	CHECK(fpr[14].ps0 == ldexp(1.0, -140) && ((fpscr >> 12) & 0x1F) == 0x14);
	//estimates within the manual's bound
	fpr[15].ps0 = 3.0;
	fpr[15].ps1 = 0.1;
	cpu_opcode_ps_res(op_ps(24, 16, 0, 15, 0, 0));
	CHECK(fabs(fpr[16].ps0 * 3.0 - 1) < 1.0 / 4096 && fabs(fpr[16].ps1 * 0.1 - 1) < 1.0 / 4096);
	cpu_opcode_ps_rsqrte(op_ps(26, 16, 0, 15, 0, 0));
	CHECK(fabs(fpr[16].ps0 * fpr[16].ps0 * 3.0 - 1) < 2.0 / 4096);
	//compare , unordered + vxvc for cmpo
	fpscr_write(0);
	fpr[17].ps0 = qnan();
	cpu_opcode_ps_cmpo0(0x10000040 | 3 << 23 | 17 << 16 | 1 << 11);
	CHECK(cr_get_field(3) == 1 && (fpscr & FPSCR_VXVC) && ((fpscr >> 12) & 0xF) == 1);
	fpscr_write(0);
}

static int quant_tests()
{
	fails = 0;
	t_dequant();
	t_quant();
	t_handlers();
	t_arith();
	gc_reset(0x80003100);
	return fails;
}
UNIT_TEST(quant, quant_tests);
