//random ops through the dut vs the c model's pe (mdl_pe_px , bit exact w/ sw_pe.cpp) and its depth tests : every
//efb format , blend / subtract / logic op , dst alpha , dither , fog , write mask , late and isp depth tests ,
//clears and fills , back to back ops on one word (the stage b forward)
#include "sim.h"

static u32 rs;
static u32 rnd()
{
	rs ^= rs << 13;
	rs ^= rs >> 17;
	rs ^= rs << 5;
	return rs;
}

static bool ztest(u32 func, u32 z, u32 old)
{
	switch (func)
	{
	case 0:
		return false;
	case 1:
		return z < old;
	case 2:
		return z == old;
	case 3:
		return z <= old;
	case 4:
		return z > old;
	case 5:
		return z != old;
	case 6:
		return z >= old;
	default:
		return true;
	}
}

//a random pe state : the pe group's bp words , WMASK
static void rnd_state(gx_snap* sn, mdl_state* s, dut* d)
{
	memset(sn, 0, sizeof(*sn));
	u32 r = rnd();
	sn->bp[BP_PE_CTRL] = (r & 3) == 3 ? rnd() & 0xFFFFFF : r >> 2 & 3 ? (r >> 4) % 3
	                                                                  : rnd() & 7;
	sn->bp[BP_ZMODE] = rnd() & 0x1F;
	sn->bp[BP_BLEND] = rnd() & 0xFFFF;
	sn->bp[BP_CONST_ALPHA] = rnd() & 0x1FF;
	if (rnd() & 1)
	{
		for (u32 i = 0; i < 6; i++)
			sn->bp[BP_FOG_RANGE + i] = rnd() & 0xFFFFFF;
		for (u32 i = 0; i < 4; i++)
			sn->bp[BP_FOG0 + i] = rnd() & 0xFFFFFF;
		sn->bp[BP_FOG0 + 1] = rnd() & 0xFFFF;
		sn->bp[BP_FOG0 + 2] = rnd() & 31;
	}
	sn->bp[BP_FOG_COLOR] = rnd() & 0xFFFFFF;
	memset(s, 0, sizeof(*s));
	mdl_pe_setup(s, sn);
	u32 w = rnd() & 3;
	s->wmask = w == 0 ? rnd() & 0xFFFFFF : gv_wmask(sn->bp[BP_PE_CTRL], sn->bp[BP_BLEND] | (w == 1 ? 0x18 : 0));
	static const u8 regs[5] = { BP_ZMODE, BP_BLEND, BP_CONST_ALPHA, BP_PE_CTRL, BP_FOG_COLOR };
	for (u32 i = 0; i < 5; i++)
	{
		dut_cmd c = dut_op(OP_BP);
		c.w[0] = (u32)regs[i] << 24 | sn->bp[regs[i]];
		dut_push(d, &c);
	}
	//a word the dut ignores (pe group pad , other registers)
	dut_cmd p = dut_op(OP_BP);
	p.w[0] = 0xFF000000 | (rnd() & 0xFFFFFF);
	dut_push(d, &p);
	dut_cmd wm = dut_op(OP_WMASK);
	dut_set(&wm, 0, 24, s->wmask);
	dut_push(d, &wm);
}

u32 sim_fuzz(dut* d, u32 iters, u32 seed, bool verbose)
{
	rs = seed * 0x9E3779B9u + 0x1234567u;
	mdl* m = new mdl();
	u32 fails = 0;
	static u32 rc[1024], rz[1024];
	for (u32 it = 0; it < iters; it++)
	{
		//tile : clear or fill each plane
		u32 cv = rnd() & 0xFFFFFF, zv = rnd() & 0xFFFFFF;
		bool cc = (rnd() & 3) == 0, cz = (rnd() & 3) == 0;
		dut_cmd b = dut_op(OP_BEGIN);
		dut_set(&b, 0, 24, cv);
		dut_set(&b, 24, 24, zv);
		dut_set(&b, 48, 1, cc);
		dut_set(&b, 49, 1, cz);
		dut_push(d, &b);
		u32 zmax = rnd() & 1 ? 0xFFFFFF : 0x3F;//small z range : equal compares happen
		for (u32 k = 0; k < 1024; k++)
		{
			m->tb_c[k] = cc ? cv : rnd() & 0xFFFFFF;
			m->tb_z[k] = cz ? zv : rnd() & zmax;
		}
		if (!cc || !cz)
			for (u32 k = 0; k < 1024; k++)
			{
				dut_cmd f = dut_op(OP_FILL);
				dut_set(&f, 0, 10, k);
				dut_set(&f, 10, 1, !cc);
				dut_set(&f, 11, 1, !cz);
				dut_set(&f, 12, 24, m->tb_c[k]);
				dut_set(&f, 36, 24, m->tb_z[k]);
				dut_push(d, &f);
			}
		m->tb_cw = m->tb_zw = false;
		gx_snap sn;
		mdl_state s;
		rnd_state(&sn, &s, d);
		u32 nops = 64 + rnd() % 512, hot = rnd() & 1023;
		for (u32 i = 0; i < nops; i++)
		{
			u32 r = rnd();
			if ((r & 63) == 0)
			{
				rnd_state(&sn, &s, d);
				continue;
			}
			//half the ops hit a few words (the forward , read after write)
			u32 k = r >> 6 & 1 ? (hot + (r >> 7 & 3)) & 1023 : rnd() & 1023;
			u32 z = rnd() & zmax;
			if ((r >> 9 & 7) == 0)
			{
				u32 func = rnd() & 7;
				bool upd = rnd() & 1, z16 = rnd() & 1;
				dut_cmd c = dut_zisp(k, z, func, upd, z16);
				dut_push(d, &c);
				u32 zz = z16 ? z & 0xFFFF00 : z;
				if (ztest(func, zz, m->tb_z[k]) && upd)
				{
					m->tb_z[k] = zz;
					m->tb_zw = true;
				}
				continue;
			}
			u8 col[4];
			u32 cr = rnd();
			memcpy(col, &cr, 4);
			bool pez = rnd() & 1;
			u32 x = k & 31, y = k >> 5, f = s.fog.type ? gx_fog_factor(&s.fog, (s32)x, s.ofs_x, z) : 0;
			dut_cmd c = dut_px(k, col, z, f, pez);
			dut_push(d, &c);
			if (pez)
			{
				u32 zz = s.z16 ? z & 0xFFFF00 : z;
				if (!ztest(s.zfunc, zz, m->tb_z[k]))
					continue;
				if (s.zupd)
				{
					m->tb_z[k] = zz;
					m->tb_zw = true;
				}
			}
			mdl_pe_px(m, &s, x, y, col, z);
		}
		u32 st = dut_store(d, rc, rz);
		u32 nb = 0;
		for (u32 k = 0; k < 1024; k++)
			nb += (rc[k] != m->tb_c[k]) + (rz[k] != m->tb_z[k]);
		bool fl = st == ~0u || ((st & 1) != 0) != m->tb_cw || ((st & 2) != 0) != m->tb_zw;
		if (nb || fl)
		{
			fails++;
			if (fails <= 10 || verbose)
				printf("crl_sim fuzz: round %u : %u words differ , status %X (model c %u z %u) , fmt %u blend %06X\n", it, nb, st,
				       m->tb_cw, m->tb_zw, sn.bp[BP_PE_CTRL] & 7, sn.bp[BP_BLEND]);
		}
	}
	delete m;
	return fails;
}
