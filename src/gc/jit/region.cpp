//region former : guest code -> G-IR
#include "region.h"
#include "gc/gc_context.h"
#include "gc/mem/gmem.h"

#define I_B_SELF 0x48000000

u32 rgn_blk_at(const nfn& f, u32 pc)
{
	for (u32 b = 0; b < f.nb; b++)
		if ((f.b[b].fl & BF_GHEAD) && f.b[b].gpc == pc)
			return b;
	return NIR_NOBLK;
}

//pc is inside a formed block , past its head
static bool in_blk(const nfn& f, u32 pc)
{
	for (u32 b = 0; b < f.nb; b++)
	{
		const irb& x = f.b[b];
		if ((x.fl & BF_GHEAD) && pc > x.gpc && pc < x.gpc + 4 * x.ng)
			return true;
	}
	return false;
}

//insns of the guest block at bpc (to its block ending op , the cap , or a test mode 'b .')
static u32 blk_len(u32 bpc, u32 pc, u32 cap, u32 flags)
{
	u32 n = 0;
	for (u32 a = bpc; n < cap; a += 4)
	{
		u32 w = g_fetch32(a);
		if ((flags & RF_STOPB) && w == I_B_SELF && a != pc)
			break;
		n++;
		if (gisa::ends_block(gisa::decode(w), w))
			break;
	}
	return n;
}

u32 rgn_br_target(u32 gop, u32 word, u32 pc)
{
	u32 aa = (word >> 1) & 1;
	u32 disp = 0;
	if (gop == gisa::GOP_bx)
		disp = gisa::field(gop, gisa::K_LI, word) << 2;
	else if (gop == gisa::GOP_bcx)
		disp = gisa::field(gop, gisa::K_BD, word) << 2;
	return (aa ? 0 : pc) + disp;
}

void rgn_form(nfn& f, u32 pc, const jit_profile& p, u32 flags)
{
	nfn_init(f, f.ar);
	f.pc0 = pc;
	f.mtag = gc_ctx()->mtag;
	f.props = P_GIR;
	nb_begin(f);
	u32 cap = (flags & RF_EXACT) ? 1 : GISA_BLK_CAP;
	u32 maxi = p.max_insns ? p.max_insns : 1;
	u32 maxb = p.max_blocks ? p.max_blocks : 1;
	if (maxi > NIR_MAXG)
		maxi = NIR_MAXG;
	//guest block heads to form , fifo (region order)
	u32 work[NIR_MAXB];
	u32 qh = 0, qt = 0;
	work[qt++] = pc;
	while (qh < qt && f.nb < maxb && f.ng < maxi)
	{
		u32 bpc = work[qh++];
		if (rgn_blk_at(f, bpc) != NIR_NOBLK || in_blk(f, bpc))
			continue;
		//test mode : a 'b .' at a block head out of the entry stays out (the dispatcher stops there)
		if ((flags & RF_STOPB) && bpc != pc && g_fetch32(bpc) == I_B_SELF)
			continue;
		//a block that doesn't fit whole stays out : cut short it would end where the interpreter's doesn't
		if (f.nb && f.ng + blk_len(bpc, pc, cap, flags) > maxi)
			continue;
		u16 b = nir_blk(f, bpc);
		nb_at(f, b);
		irb& x = f.b[b];
		x.fl = BF_GHEAD;
		x.g0 = f.ng;
		u32 a = bpc;
		for (;;)
		{
			if (x.ng >= cap || f.ng >= maxi)
			{
				x.fl |= BF_CAP;
				x.fpc = a;
				break;
			}
			u32 w = g_fetch32(a);
			if ((flags & RF_STOPB) && w == I_B_SELF && a != pc)
			{
				x.fl |= BF_STOPB;
				x.fpc = a;
				break;
			}
			u32 gop = gisa::decode(w);
			u16 gi = f.ng++;
			ginsn& g = f.g[gi];
			g.gpc = a;
			g.word = w;
			g.gop = (u16)gop;
			g.ofs = (u8)x.ng;
			g.gfl = 0;
			nb_add(f, (u16)gop, T_NONE, 0, 0, 0, w, gi);
			x.ng++;
			a += 4;
			if (gisa::ends_block(gop, w))
			{
				//direct branches w/o lk : the target , bc also falls through . calls , indirect branches and the other
				//block enders end the region path here
				bool lk = (w & 1) != 0;
				if (gop == gisa::GOP_bx && !lk)
					x.tpc = rgn_br_target(gop, w, a - 4);
				else if (gop == gisa::GOP_bcx && !lk)
				{
					x.tpc = rgn_br_target(gop, w, a - 4);
					x.fpc = a;
				}
				break;
			}
		}
		if (maxb > 1)
		{
			if (x.tpc && qt < NIR_MAXB)
				work[qt++] = x.tpc;
			if (x.fpc && !(x.fl & BF_STOPB) && qt < NIR_MAXB)
				work[qt++] = x.fpc;
		}
	}
	nb_end(f);
	//edges into the region : forward only w/o loops , one pred per block w/o merges
	u8 npr[NIR_MAXB];
	memset(npr, 0, sizeof(npr));
	for (u32 b = 0; b < f.nb; b++)
	{
		irb& x = f.b[b];
		u32 t[2] = { x.tpc, (x.fl & BF_STOPB) ? 0 : x.fpc };
		for (u32 s = 0; s < 2; s++)
		{
			u32 to = t[s] ? rgn_blk_at(f, t[s]) : NIR_NOBLK;
			if (to != NIR_NOBLK && !p.loops && to <= b)
				to = NIR_NOBLK;
			if (to != NIR_NOBLK && !p.merges && npr[to])
				to = NIR_NOBLK;
			if (to != NIR_NOBLK)
				npr[to]++;
			x.succ[s] = (u16)to;
		}
	}
}
