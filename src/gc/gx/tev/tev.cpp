//texture environment : indirect texturing , 16 color/alpha stages , z texture , alpha test
//
//integer model , what a wii does , measured (docs/hw/GX_RASTER.md) ; (*) : not measured , our choice , kept fixed so
//every backend can match it :
//  regs prev , c0-c2 : s11 per component (-1024..1023) , loaded from bp 0xE0-0xE7 at every pixel
//  ras , tex , konst : u8 ; the constants ONE = 255 , HALF = 128 , konst k/8 = 255 223 191 159 128 96 64 32
//  a , b , c inputs : the low 8 bits of their source , c widened to 0..256 (c + (c >> 7)) so c = 255 is b
//  d input : the whole s11 value
//  normal ops : l = a * (256 - c) + b * c , 8 fraction bits , d' = d + bias (0 , +128 , -128) ,
//    scale 1 , 2 , 4 : d' * scale +- (l * scale , rounded : + 128 >> 8) , the round is after the sign
//    scale / 2 : (d' +- (l >> 8)) >> 1 , all cut . then clamp 0..255 or saturate to s11
//  compare ops (bias 3) : d + (a op b ? c : 0) , op > or == on r (8 bit) , g:r (16) , b:g:r (24) or per
//    component (color) / alpha (alpha) , no bias/scale , the alpha unit's r/gr/bgr compares use the color
//    unit's a and b
//  stage output : the dest reg , rgb from the color unit , a from the alpha unit
//  pixel output : the low 8 bits of the last stage's results (an unclamped one wraps)
//  ras : color channel 0/1 (clamped to u8) , 2-4 channel 0 , 5 bump alpha , 6 bump alpha | its top 3 bits , 7 0
//  tex : 0 in a stage w/o texture ; konst selections 8-11 (and 12-15 for alpha) read 0
//texcoords : texels w/ GX_TC_FRAC (7) fraction bits , the low 25 bits , signed (the raster's , setup/setup.h)
//indirect :
//  ind stage k : coords of its texcoord >> scale (bp 0x25/0x26) , sampled from its map , for all 4 pixels of the quad
//  per tev stage (bp 0x10+s) : the ind texel's a , b , g are s , t , u ; format 8/5/4/3 bits : the offset is the
//    top bits , the bump alpha the rest at the top of 8 bits (8 bit format : the top 5 bits) ; bias -128 (8 bit) or
//    +1 per selected component
//    a bump source in stage 0 puts the quads elsewhere on the wii , not done here
//  matrices (bp 0x06-0x0E) : 2x3 , s1.10 entries , scale e (2 bits per reg , only 5 of the 6 bits work) , offset in
//    texels = m * (s t u) * 2^(e - 17) , as s17.7 : sum * 2^(e - 20) , floor
//  dynamic s/t matrices : (tc.s , tc.t) * the s (or t) offset * 2^(e - 20) , floor , e from matrix 0-2 , tc the stage's
//    unwrapped coordinate , 11 bits of it , s8.2 texels
//  wrap (off , 256 , 128 , 64 , 32 , 16 , 0 texels) on the stage's coordinate , then + offset (+ the previous
//    stage's result w/ add prev)
//  ind stages >= the GENMODE count read a 0 texel (*) ; matrix ids 4 , 8 , 12-15 are no offset ; the lod is always
//    from the coordinates sampled (bit 19 , lod from the unmodified ones , needs a tex_sample w/ separate lod
//    coordinates : not done)
//z texture (bp 0xF4/0xF5) : the last stage's texel as a word : z8 = a , z16 = a:r (ia8) , z24 = r:g:b (rgba8) ,
//  replace : texel + bias , add : z + texel + bias , 24 bit wrap
//  the fog's z (zf) : one a quad , the smallest of the in mask's pixels , texel + bias (*) , add : + the z at the quad's
//  center , 24 bit wrap first ; w/o a z texture setup/fog.h's
//alpha test (bp 0xF3) : two compares of the output alpha against u8 refs , and/or/xor/xnor
#include "tev.h"
#include "gc/gx/gx_regs.h"
#include "gc/gx/setup/fog.h"

struct tev_stage
{
	u8 ca, cb, cc, cd;//color inputs
	u8 cbias, csub, cclamp, cscale, cdest;
	u8 aa, ab, ac, ad;
	u8 abias, asub, aclamp, ascale, adest;
	u8 rswap, tswap;
	u8 kc, ka;//konst selections
	u8 map, coord, tex, chan;//tev order
	//indirect
	u8 bt, ifmt, ibias, bs, mid, sw, tw, addprev;
};

struct tev_ctx
{
	u32 seq;
	u32 n, nind;
	tev_stage s[16];
	s16 reg[4][4];//prev , c0 , c1 , c2 : r g b a
	u8 konst[4][4];
	u8 swap[4][4];//table -> source component of r g b a
	u8 imap[4], icoord[4], iss[4], its[4];
	s32 imtx[3][2][3];//[mtx][row][col]
	s32 iexp[3];//e - 20
	u8 aref[2], acmp[2], alogic;
	u32 zbias, zfmt, zop;
	tev_sampler* sample;
	bool fast;
	u32 used;//stages whose texels are used (an input reads them , the z texture)
	tev_deps deps;
	u32 tc_all;//deps.tc w/o skipping : every stage w/ a texture samples
};

tev_ctx* tev_create()
{
	tev_ctx* t = (tev_ctx*)calloc(1, sizeof(tev_ctx));
	if (t)
	{
		t->sample = tex_sample;
		t->fast = true;
	}
	return t;
}

void tev_destroy(tev_ctx* t)
{
	free(t);
}

void tev_set_sampler(tev_ctx* t, tev_sampler* fn)
{
	t->sample = fn ? fn : tex_sample;
}

void tev_set_fast(tev_ctx* t, bool on)
{
	t->fast = on;
}

void tev_get_deps(const tev_ctx* t, tev_deps* d)
{
	*d = t->deps;
	if (!t->fast || t->sample != tex_sample)
		d->tc = t->tc_all;
}

//what the stages read (end of tev_setup) . a stage's texels (tex) only reach its own inputs (color 8 , 9 ,
//alpha 4) and , at the last stage , the z texture ; a stage w/o texture zeroes tex . its coordinates (st) also
//reach the next stage w/ add prev . ras is the stage's channel (0 , 1 : the quad's color ; others are bump
//alpha or 0)
static void deps_setup(tev_ctx* t)
{
	tev_deps* d = &t->deps;
	d->zop = t->zop == 1 || t->zop == 2 ? t->zop : 0;
	d->tc = d->ras = 0;
	d->tex = false;
	t->used = 0;
	for (u32 k = 0; k < t->nind; k++)
	{
		d->tc |= 1 << t->icoord[k];
		d->tex = true;
	}
	t->tc_all = d->tc;
	u32 chain = 0;
	for (u32 si = 0; si < t->n; si++)
	{
		const tev_stage* s = &t->s[si];
		const u8 ci[4] = { s->ca, s->cb, s->cc, s->cd }, ai[4] = { s->aa, s->ab, s->ac, s->ad };
		bool tex = si == t->n - 1 && d->zop, ras = false;
		for (u32 k = 0; k < 4; k++)
		{
			tex |= ci[k] == 8 || ci[k] == 9 || ai[k] == 4;
			ras |= ci[k] == 10 || ci[k] == 11 || ai[k] == 5;
		}
		if (ras && s->chan < 2)
			d->ras |= 1 << s->chan;
		chain = 1 << s->coord | (s->addprev ? chain : 0);
		if (!s->tex)
			continue;
		d->tex = true;
		t->tc_all |= chain;
		if (tex)
		{
			t->used |= 1 << si;
			d->tc |= chain;
		}
	}
}

static INLINE s32 sext11(u32 v)
{
	return (s32)((v & 0x7FF) ^ 0x400) - 0x400;
}

void tev_setup(tev_ctx* t, const gx_snap* st)
{
	const u32* bp = st->bp;
	t->seq = st->seq;
	t->n = ((bp[BP_GENMODE] >> 10) & 15) + 1;
	t->nind = (bp[BP_GENMODE] >> 16) & 7;
	if (t->nind > 4)
		t->nind = 4;
	for (u32 i = 0; i < 16; i++)
	{
		tev_stage* s = &t->s[i];
		u32 c = bp[BP_TEV_COLOR + i * 2];
		u32 a = bp[BP_TEV_ALPHA + i * 2];
		s->cd = c & 15;
		s->cc = (c >> 4) & 15;
		s->cb = (c >> 8) & 15;
		s->ca = (c >> 12) & 15;
		s->cbias = (c >> 16) & 3;
		s->csub = (c >> 18) & 1;
		s->cclamp = (c >> 19) & 1;
		s->cscale = (c >> 20) & 3;
		s->cdest = (c >> 22) & 3;
		s->rswap = a & 3;
		s->tswap = (a >> 2) & 3;
		s->ad = (a >> 4) & 7;
		s->ac = (a >> 7) & 7;
		s->ab = (a >> 10) & 7;
		s->aa = (a >> 13) & 7;
		s->abias = (a >> 16) & 3;
		s->asub = (a >> 18) & 1;
		s->aclamp = (a >> 19) & 1;
		s->ascale = (a >> 20) & 3;
		s->adest = (a >> 22) & 3;
		u32 k = bp[BP_TEV_KSEL + i / 2] >> ((i & 1) * 10);
		s->kc = (k >> 4) & 31;
		s->ka = (k >> 9) & 31;
		u32 o = bp[BP_TEV_ORDER + i / 2] >> ((i & 1) * 12);
		s->map = o & 7;
		s->coord = (o >> 3) & 7;
		s->tex = (o >> 6) & 1;
		s->chan = (o >> 7) & 7;
		//codes 2-4 read channel 0 , color and alpha (measured)
		if (s->chan >= 2 && s->chan <= 4)
			s->chan = 0;
		u32 ic = bp[BP_IND_CMD + i];
		s->bt = ic & 3;
		s->ifmt = (ic >> 2) & 3;
		s->ibias = (ic >> 4) & 7;
		s->bs = (ic >> 7) & 3;
		s->mid = (ic >> 9) & 15;
		s->sw = (ic >> 13) & 7;
		s->tw = (ic >> 16) & 7;
		s->addprev = (ic >> 20) & 1;
	}
	for (u32 r = 0; r < 4; r++)
	{
		u32 lo = st->tevreg[0][r * 2], hi = st->tevreg[0][r * 2 + 1];
		t->reg[r][0] = (s16)sext11(lo);
		t->reg[r][3] = (s16)sext11(lo >> 12);
		t->reg[r][2] = (s16)sext11(hi);
		t->reg[r][1] = (s16)sext11(hi >> 12);
		lo = st->tevreg[1][r * 2];
		hi = st->tevreg[1][r * 2 + 1];
		t->konst[r][0] = (u8)lo;
		t->konst[r][3] = (u8)(lo >> 12);
		t->konst[r][2] = (u8)hi;
		t->konst[r][1] = (u8)(hi >> 12);
	}
	for (u32 i = 0; i < 4; i++)
	{
		u32 rg = bp[BP_TEV_KSEL + i * 2], ba = bp[BP_TEV_KSEL + i * 2 + 1];
		t->swap[i][0] = rg & 3;
		t->swap[i][1] = (rg >> 2) & 3;
		t->swap[i][2] = ba & 3;
		t->swap[i][3] = (ba >> 2) & 3;
	}
	u32 ref = bp[BP_IND_REF];
	for (u32 i = 0; i < 4; i++)
	{
		t->imap[i] = (ref >> (i * 6)) & 7;
		t->icoord[i] = (ref >> (i * 6 + 3)) & 7;
		u32 sc = bp[BP_IND_SCALE0 + i / 2] >> ((i & 1) * 8);
		t->iss[i] = sc & 15;
		t->its[i] = (sc >> 4) & 15;
	}
	for (u32 m = 0; m < 3; m++)
	{
		u32 e = 0;
		for (u32 c = 0; c < 3; c++)
		{
			u32 v = bp[BP_IND_MTX + m * 3 + c];
			t->imtx[m][0][c] = sext11(v);
			t->imtx[m][1][c] = sext11(v >> 11);
			e |= ((v >> 22) & 3) << (c * 2);
		}
		t->iexp[m] = (s32)(e & 31) - 20;
	}
	u32 at = bp[BP_ALPHA_TEST];
	t->aref[0] = at & 0xFF;
	t->aref[1] = (at >> 8) & 0xFF;
	t->acmp[0] = (at >> 16) & 7;
	t->acmp[1] = (at >> 19) & 7;
	t->alogic = (at >> 22) & 3;
	t->zbias = bp[BP_ZTEX0] & 0xFFFFFF;
	t->zfmt = bp[BP_ZTEX1] & 3;
	t->zop = (bp[BP_ZTEX1] >> 2) & 3;
	//op 3 adds , as 1 (measured)
	if (t->zop == 3)
		t->zop = 1;
	deps_setup(t);
}

bool tev_flat(const tev_ctx* t, const tex_ctx* tx)
{
	if (t->sample != tex_sample || t->nind || t->zop == 1)
		return false;
	for (u32 si = 0; si < t->n; si++)
		if ((t->used >> si & 1) && !tex_map_flat(tx, t->s[si].map))
			return false;
	return true;
}

void tev_touch(const tev_ctx* t, const tex_ctx* tx)
{
	for (u32 k = 0; k < t->nind; k++)
		tex_touch(tx, t->imap[k]);
	for (u32 si = 0; si < t->n; si++)
		if (t->s[si].tex)
			tex_touch(tx, t->s[si].map);
}

void tev_copy(tev_ctx* d, const tev_ctx* s)
{
	memcpy(d, s, sizeof(tev_ctx));
}

u32 tev_maps(const tev_ctx* t, u8* out)
{
	u32 n = 0;
	for (u32 k = 0; k < t->nind; k++)
		out[n++] = t->imap[k];
	for (u32 si = 0; si < t->n; si++)
		if (t->s[si].tex)
			out[n++] = t->s[si].map;
	return n;
}

bool tev_sampler_default(const tev_ctx* t)
{
	return t->sample == tex_sample;
}

bool tev_resolve(const tev_ctx* t, const tex_ctx* tx)
{
	if (t->sample != tex_sample)
		return false;
	u8 m[20];
	u32 n = tev_maps(t, m);
	for (u32 i = 0; i < n; i++)
		if (!tex_resolve(tx, m[i]))
			return false;
	return true;
}

u32 tev_fetch_plan(const tev_ctx* t, tev_fetch* out)
{
	u32 n = 0;
	for (u32 k = 0; k < t->nind; k++)
	{
		tev_fetch* f = &out[n++];
		f->ind = 1;
		f->idx = (u8)k;
		f->map = t->imap[k];
		f->coord = t->icoord[k];
		f->dep = f->bt = 0;
	}
	bool chain = false;
	for (u32 si = 0; si < t->n; si++)
	{
		const tev_stage* s = &t->s[si];
		bool own = (s->mid & 3) && (s->mid >> 2) < 3 && s->bt < t->nind;
		bool dep = own || (s->addprev && chain);
		chain = dep;
		if (!s->tex)
			continue;
		tev_fetch* f = &out[n++];
		f->ind = 0;
		f->idx = (u8)si;
		f->map = s->map;
		f->coord = s->coord;
		f->dep = dep;
		f->bt = s->bt;
	}
	return n;
}

bool tev_atest_kills(const tev_ctx* t)
{
	//compare 0 never , 7 always
	bool a0 = t->acmp[0] == 7, a1 = t->acmp[1] == 7, n0 = t->acmp[0] == 0, n1 = t->acmp[1] == 0;
	switch (t->alogic)
	{
	case 0:
		return !(a0 && a1);
	case 1:
		return !(a0 || a1);
	case 2:
		return !((a0 && n1) || (n0 && a1));
	default:
		return !((a0 && a1) || (n0 && n1));
	}
}

//texcoord c of the quad as s17.7 , converted when first used
static INLINE void tc_need(s32 tc[8][4][2], u32* ok, const gx_quad* in, u32 c)
{
	if (*ok & (1 << c))
		return;
	for (u32 p = 0; p < 4; p++)
	{
		tc[c][p][0] = in->tc[c][p][0];
		tc[c][p][1] = in->tc[c][p][1];
	}
	*ok |= 1 << c;
}

//25 bits , signed
static INLINE s32 tc_wrap(u32 v)
{
	return (s32)(v << 7) >> 7;
}

//v * 2^sh , floor , |v| < 2^20 , sh -20 .. 11
static INLINE u32 tc_scale(s32 v, s32 sh)
{
	return sh >= 0 ? (u32)v << sh : (u32)(v >> -sh);
}

static INLINE s32 tev_sat(s32 v, u32 clamp)
{
	if (clamp)
		return v < 0 ? 0 : v > 255 ? 255
		                           : v;
	return v < -1024 ? -1024 : v > 1023 ? 1023
	                                    : v;
}

static INLINE s32 tev_lerp(u32 a, u32 b, u32 c, s32 d, u32 sub, u32 bias, u32 scale, u32 clamp)
{
	u32 c9 = c + (c >> 7);
	s32 l = (s32)(a * (256 - c9) + b * c9);
	d += bias == 1 ? 128 : bias == 2 ? -128
	                                 : 0;
	if (scale == 3)
	{
		l >>= 8;
		return tev_sat((d + (sub ? -l : l)) >> 1, clamp);
	}
	l <<= scale;
	return tev_sat(d * (1 << scale) + (((sub ? -l : l) + 128) >> 8), clamp);
}

static INLINE bool tev_cmp(u32 op, u32 a, u32 b)
{
	return (op & 1) ? a == b : a > b;
}

static INLINE u32 pack_cmp(u32 op, const u8* v)
{
	switch (op >> 1)
	{
	case 0:
		return v[0];
	case 1:
		return v[0] | v[1] << 8;
	default:
		return v[0] | v[1] << 8 | v[2] << 16;
	}
}

static INLINE bool atest(u32 op, u32 a, u32 ref)
{
	switch (op)
	{
	case 0:
		return false;
	case 1:
		return a < ref;
	case 2:
		return a == ref;
	case 3:
		return a <= ref;
	case 4:
		return a > ref;
	case 5:
		return a != ref;
	case 6:
		return a >= ref;
	default:
		return true;
	}
}

//konst value of a selection , comp 0-2 (color) or 3 (alpha)
static INLINE u8 konst_sel(const tev_ctx* t, u32 sel, u32 comp)
{
	static const u8 k8[8] = { 255, 223, 191, 159, 128, 96, 64, 32 };
	if (sel < 8)
		return k8[sel];
	if (sel < 12)
		return 0;
	if (sel < 16)
		return comp == 3 ? 0 : t->konst[sel - 12][comp];
	//16-19 r , 20-23 g , 24-27 b , 28-31 a
	return t->konst[sel & 3][(sel - 16) >> 2];
}

static const u8 ind_osh[4] = { 0, 3, 4, 5 };//offset : texel >>
static const u8 ind_bsh[4] = { 0, 5, 4, 3 };//bump alpha : texel <<
static const u8 ind_zero[4] = { 0, 0, 0, 0 };
static const s32 ind_wrap[8] = { 0, 256, 128, 64, 32, 16, 0, 0 };

void tev_shade(const tev_ctx* t, const tex_ctx* tx, const gx_quad* in, gx_quad_out* out)
{
	u32 mask = in->mask;
	out->mask = 0;
	for (u32 i = 0; i < 4; i++)
		out->z[i] = in->z[i];
	out->zf = gx_fog_z(in->zf, mask & 15);
	if (!mask)
		return;

	//texcoords , fixed point when first used
	s32 tc[8][4][2];
	u32 tc_ok = 0;

	//indirect stages
	u8 itex[4][4][4];
	memset(itex, 0, sizeof(itex));
	for (u32 k = 0; k < t->nind; k++)
	{
		u32 c = t->icoord[k];
		tc_need(tc, &tc_ok, in, c);
		s32 st[4][2];
		for (u32 p = 0; p < 4; p++)
		{
			st[p][0] = tc[c][p][0] >> t->iss[k];
			st[p][1] = tc[c][p][1] >> t->its[k];
		}
		//all 4 pixels , the uncovered ones' coordinates count for the lod
		t->sample(tx, t->imap[k], st, 15, itex[k]);
	}

	s16 reg[4][4][4];//[pixel][reg][comp]
	for (u32 p = 0; p < 4; p++)
		memcpy(reg[p], t->reg, sizeof(t->reg));
	s32 prev_tc[4][2];
	memset(prev_tc, 0, sizeof(prev_tc));
	//texels no input reads : the stage just touches its map (tev_set_fast)
	bool skip = t->fast && t->sample == tex_sample;
	u8 tex[4][4];
	memset(tex, 0, sizeof(tex));
	u32 last_c = 0, last_a = 0;

	for (u32 si = 0; si < t->n; si++)
	{
		const tev_stage* s = &t->s[si];
		tc_need(tc, &tc_ok, in, s->coord);
		//indirect : texcoord + bump alpha
		s32 st[4][2];
		u8 bump[4];
		for (u32 p = 0; p < 4; p++)
		{
			const u8* it = s->bt < t->nind ? itex[s->bt][p] : ind_zero;
			u32 raw[3] = { it[3], it[2], it[1] };
			bump[p] = s->bs ? (u8)(raw[s->bs - 1] << ind_bsh[s->ifmt] & (s->ifmt ? 0xFF : 0xF8)) : 0;
			s32 off[3];
			for (u32 j = 0; j < 3; j++)
			{
				off[j] = (s32)(raw[j] >> ind_osh[s->ifmt]);
				if (s->ibias & (1 << j))
					off[j] += s->ifmt ? 1 : -128;
			}
			s32 base[2] = { tc[s->coord][p][0], tc[s->coord][p][1] };
			u32 o[2] = { 0, 0 };
			u32 m = s->mid & 3, kind = s->mid >> 2;
			if (m && kind < 3)
			{
				m--;
				if (kind == 0)
				{
					for (u32 r = 0; r < 2; r++)
					{
						s32 sum = t->imtx[m][r][0] * off[0] + t->imtx[m][r][1] * off[1] + t->imtx[m][r][2] * off[2];
						o[r] = tc_scale(sum, t->iexp[m]);
					}
				}
				else
				{
					s32 f = kind == 1 ? off[0] : off[1];
					for (u32 r = 0; r < 2; r++)
						o[r] = tc_scale(sext11((u32)(base[r] >> 5)) * f, t->iexp[m]);
				}
			}
			for (u32 r = 0; r < 2; r++)
			{
				u32 w = r ? s->tw : s->sw;
				s32 b = base[r];
				if (w)
					b = ind_wrap[w] ? b & ((ind_wrap[w] << GX_TC_FRAC) - 1) : 0;
				u32 v = (u32)b + o[r];
				if (s->addprev)
					v += (u32)prev_tc[p][r];
				st[p][r] = prev_tc[p][r] = tc_wrap(v);
			}
		}

		if (s->tex && skip && !(t->used >> si & 1))
			tex_touch(tx, s->map);
		else if (s->tex)
		{
			u8 raw[4][4];
			memset(raw, 0, sizeof(raw));
			t->sample(tx, s->map, st, mask, raw);
			const u8* sw = t->swap[s->tswap];
			for (u32 p = 0; p < 4; p++)
				for (u32 c = 0; c < 4; c++)
					tex[p][c] = raw[p][sw[c]];
			if (si == t->n - 1 && t->zop)
			{
				u32 zmin = 0xFFFFFF;
				for (u32 p = 0; p < 4; p++)
				{
					u32 zt;
					if (t->zfmt == 0)
						zt = raw[p][3];
					else if (t->zfmt == 1)
						zt = raw[p][3] << 8 | raw[p][0];
					else
						zt = raw[p][0] << 16 | raw[p][1] << 8 | raw[p][2];
					u32 zf = (zt + t->zbias + (t->zop == 1 ? in->zf[GX_FZ_FLOOR] : 0)) & 0xFFFFFF;
					if ((mask >> p & 1) && zf < zmin)
						zmin = zf;
					if (t->zop == 1)
						out->z[p] = (in->z[p] + zt + t->zbias) & 0xFFFFFF;
					else if (t->zop == 2)
						out->z[p] = (zt + t->zbias) & 0xFFFFFF;
				}
				if (t->zop < 3)
					out->zf = zmin;
			}
		}
		else
		{
			memset(tex, 0, sizeof(tex));
			if (si == t->n - 1 && t->zop)
			{
				for (u32 p = 0; p < 4; p++)
				{
					if (t->zop == 1)
						out->z[p] = (in->z[p] + t->zbias) & 0xFFFFFF;
					else if (t->zop == 2)
						out->z[p] = t->zbias;
				}
				if (t->zop < 3)
					out->zf = (t->zbias + (t->zop == 1 ? in->zf[GX_FZ_FLOOR] : 0)) & 0xFFFFFF;
			}
		}

		const u8* rsw = t->swap[s->rswap];
		u8 kc[3], ka;
		for (u32 c = 0; c < 3; c++)
			kc[c] = konst_sel(t, s->kc, c);
		ka = konst_sel(t, s->ka, 3);

		for (u32 p = 0; p < 4; p++)
		{
			u8 ras0[4], ras[4];
			if (s->chan < 2)
			{
				for (u32 c = 0; c < 4; c++)
				{
					s32 v = in->clr[s->chan][p][c];
					ras0[c] = (u8)(v < 0 ? 0 : v > 255 ? 255
					                                   : v);
				}
			}
			else
			{
				u8 b = s->chan == 5 ? bump[p] : s->chan == 6 ? (u8)(bump[p] | bump[p] >> 5)
				                                             : 0;
				ras0[0] = ras0[1] = ras0[2] = ras0[3] = b;
			}
			for (u32 c = 0; c < 4; c++)
				ras[c] = ras0[rsw[c]];

			s16(*rg)[4] = reg[p];
			//color sources : 3 components , full values (d) , low 8 bits for a b c
			s32 cin[4][3];
			const u8 csel[4] = { s->ca, s->cb, s->cc, s->cd };
			for (u32 k = 0; k < 4; k++)
			{
				u32 q = csel[k];
				for (u32 c = 0; c < 3; c++)
				{
					s32 v;
					if (q < 8)
						v = rg[q >> 1][q & 1 ? 3 : c];
					else
						switch (q)
						{
						case 8:
							v = tex[p][c];
							break;
						case 9:
							v = tex[p][3];
							break;
						case 10:
							v = ras[c];
							break;
						case 11:
							v = ras[3];
							break;
						case 12:
							v = 255;
							break;
						case 13:
							v = 128;
							break;
						case 14:
							v = kc[c];
							break;
						default:
							v = 0;
							break;
						}
					cin[k][c] = v;
				}
			}
			s32 ain[4];
			const u8 asel[4] = { s->aa, s->ab, s->ac, s->ad };
			for (u32 k = 0; k < 4; k++)
			{
				u32 q = asel[k];
				s32 v;
				if (q < 4)
					v = rg[q][3];
				else if (q == 4)
					v = tex[p][3];
				else if (q == 5)
					v = ras[3];
				else if (q == 6)
					v = ka;
				else
					v = 0;
				ain[k] = v;
			}

			u8 ca8[3], cb8[3];
			for (u32 c = 0; c < 3; c++)
			{
				ca8[c] = (u8)cin[0][c];
				cb8[c] = (u8)cin[1][c];
			}
			s32 rc[3], ra;
			if (s->cbias == 3)
			{
				u32 op = s->cscale << 1 | s->csub;
				bool all = tev_cmp(op, pack_cmp(op, ca8), pack_cmp(op, cb8));
				for (u32 c = 0; c < 3; c++)
				{
					bool hit = op >= 6 ? tev_cmp(op, ca8[c], cb8[c]) : all;
					rc[c] = tev_sat(cin[3][c] + (hit ? (u8)cin[2][c] : 0), s->cclamp);
				}
			}
			else
			{
				for (u32 c = 0; c < 3; c++)
					rc[c] = tev_lerp((u8)cin[0][c], (u8)cin[1][c], (u8)cin[2][c], cin[3][c], s->csub, s->cbias, s->cscale, s->cclamp);
			}
			if (s->abias == 3)
			{
				u32 op = s->ascale << 1 | s->asub;
				bool hit = op >= 6 ? tev_cmp(op, (u8)ain[0], (u8)ain[1]) : tev_cmp(op, pack_cmp(op, ca8), pack_cmp(op, cb8));
				ra = tev_sat(ain[3] + (hit ? (u8)ain[2] : 0), s->aclamp);
			}
			else
				ra = tev_lerp((u8)ain[0], (u8)ain[1], (u8)ain[2], ain[3], s->asub, s->abias, s->ascale, s->aclamp);
			for (u32 c = 0; c < 3; c++)
				rg[s->cdest][c] = (s16)rc[c];
			rg[s->adest][3] = (s16)ra;
		}
		last_c = s->cdest;
		last_a = s->adest;
	}

	u32 pass = 0;
	for (u32 p = 0; p < 4; p++)
	{
		for (u32 c = 0; c < 3; c++)
			out->c[p][c] = (u8)reg[p][last_c][c];
		u32 a = (u8)reg[p][last_a][3];
		out->c[p][3] = (u8)a;
		bool t0 = atest(t->acmp[0], a, t->aref[0]);
		bool t1 = atest(t->acmp[1], a, t->aref[1]);
		bool ok;
		switch (t->alogic)
		{
		case 0:
			ok = t0 && t1;
			break;
		case 1:
			ok = t0 || t1;
			break;
		case 2:
			ok = t0 != t1;
			break;
		default:
			ok = t0 == t1;
			break;
		}
		if (ok)
			pass |= 1 << p;
	}
	out->mask = mask & pass;
}
