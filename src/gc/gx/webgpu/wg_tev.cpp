//webgpu tev module (wgsl/tev.wgsl) : per state aux words , the parts of tev/tev.cpp's tev_setup that are
//per state (regs , konst , swap tables , ind matrices) ; the per stage words are decoded by the shader
//aux layout (wgsl/tev.wgsl's TA_*) :
//  0-7 regs prev c0 c1 c2 : word 2r = r | g << 16 , 2r + 1 = b | a << 16 (s16 each)
//  8-11 konst 0-3 : r | g << 8 | b << 16 | a << 24
//  12 swap tables : table i comp c at bits (4i + c) * 2
//  13-30 ind matrices [m][row][col] (s32) , 31-33 their exponent (5 bits) - 20
//  34 stages | ind stages << 8 , 35 alpha test , 36 z bias , 37 z format | op << 2
//  38 ind stage k : map | coord << 3 at bits 8k ; 39 ind stage k : s scale | t scale << 4 at bits 8k
#include "wg.h"
#include "gc/gx/gx_regs.h"

static s32 sext11(u32 v)
{
	return (s32)((v & 0x7FF) ^ 0x400) - 0x400;
}

void wg_tev_state(const gx_snap* st, u32* aux)
{
	const u32* bp = st->bp;
	for (u32 r = 0; r < 4; r++)
	{
		u32 lo = st->tevreg[0][r * 2], hi = st->tevreg[0][r * 2 + 1];
		aux[r * 2] = ((u32)sext11(lo) & 0xFFFF) | (u32)sext11(hi >> 12) << 16;
		aux[r * 2 + 1] = ((u32)sext11(hi) & 0xFFFF) | (u32)sext11(lo >> 12) << 16;
		lo = st->tevreg[1][r * 2];
		hi = st->tevreg[1][r * 2 + 1];
		aux[8 + r] = (lo & 0xFF) | ((hi >> 12) & 0xFF) << 8 | (hi & 0xFF) << 16 | ((lo >> 12) & 0xFF) << 24;
	}
	u32 sw = 0;
	for (u32 i = 0; i < 4; i++)
	{
		u32 rg = bp[BP_TEV_KSEL + i * 2], ba = bp[BP_TEV_KSEL + i * 2 + 1];
		sw |= ((rg & 15) | (ba & 15) << 4) << (i * 8);
	}
	aux[12] = sw;
	for (u32 m = 0; m < 3; m++)
	{
		u32 e = 0;
		for (u32 c = 0; c < 3; c++)
		{
			u32 v = bp[BP_IND_MTX + m * 3 + c];
			aux[13 + m * 6 + c] = (u32)sext11(v);
			aux[13 + m * 6 + 3 + c] = (u32)sext11(v >> 11);
			e |= ((v >> 22) & 3) << (c * 2);
		}
		aux[31 + m] = (u32)((s32)(e & 31) - 20);
	}
	u32 nind = (bp[BP_GENMODE] >> 16) & 7;
	aux[34] = (((bp[BP_GENMODE] >> 10) & 15) + 1) | (nind > 4 ? 4 : nind) << 8;
	aux[35] = bp[BP_ALPHA_TEST];
	aux[36] = bp[BP_ZTEX0] & 0xFFFFFF;
	aux[37] = bp[BP_ZTEX1] & 15;
	u32 ref = bp[BP_IND_REF], sc = 0;
	for (u32 i = 0; i < 4; i++)
		sc |= ((bp[BP_IND_SCALE0 + i / 2] >> ((i & 1) * 8)) & 0xFF) << (i * 8);
	aux[38] = (ref & 0x3F) | ((ref >> 6) & 0x3F) << 8 | ((ref >> 12) & 0x3F) << 16 | ((ref >> 18) & 0x3F) << 24;
	aux[39] = sc;
}
