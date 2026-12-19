//gx workload profiler (prf.h) : per frame counters , the cache models fed inline , the report
//
//ring : the setup packet a triangle takes from the a9 to the fpga , two formats :
//  packed : PK_HDR (state id , flags , bbox , 3 edges from the 1/16 px snapped ints) + a plane (PK_PLANE , 3 x 32 bit)
//    for z (z compare or fog on) , each of r g b a of a raster color , s t of a texcoord (+ q when its texgen is
//    projective) and 1/w (texcoords w/ a perspective projection) , rounded up to 16 bytes (the 128 bit port)
//  unpacked : the worst case , all of them (2 colors , 8 projective texcoords)
//  + 4 bytes a bp write (state)
//efb : color reads when blend / logic op need the dst , z reads when z compare is on w/ a func other than never /
//  always (early : the covered pixels , late : the alpha test's) , writes for the pixels written . a partial color mask (color or alpha update off) is a
//  byte masked write at 4 bytes a pixel (rgba6 kept as 4 bytes) , no dst read (pc_efb pw)
//binned : per tile size an efb that holds every tile (a binning engine , COMMANDS.md 5 , 9) , written back and
//  dropped at every segment end (copy , fence , peek/poke) , z not written back when the copy clears it
//bins : triangle x tile pairs , bbox (what a bbox binner sends) and covered (tiles w/ a rasterized quad)
//texture : the texels tex_sample reads (tex_taps_get) as 32 byte lines of guest ram , rgba8 its 2 lines ; tmem
//  (preloaded) maps aren't cached (the preload's bytes count) . immediate order (the triangles') , and binned : the
//  segment's lines logged w/ their 32x32 bin and invalidate epoch , replayed bin by bin at its end (stable) into a
//  second set of models , invalidated where the epoch changes
//fill clocks (fpga , per quad) : a pixel costs max(1 , its sample clocks) (a sample a clock , trilinear 2 , + the
//  bank conflicts of its footprint) , covered pixels the early z kills 1 ; 1 px/clk : a sampler , 4 banks , the
//  pixels' sum ; 2 px/clk : a sampler a pipe , the quad's rows in lock step on 8 banks , the rows' sum ; flat :
//  quads w/o a texture stage at 4 px/clk (1 clock)
#include "prf.h"
#include "prf_cache.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/host/video_out.h"
#include "gc/mem/gmem.h"
#include <chrono>

bool gx_prf_en, gx_prf;
u64 gx_prf_be_clk;

#define WARM 30//fields the hooks are on before the window

#define PK_HDR 40
#define PK_PLANE 12
#define PK_MAX (PK_HDR + PK_PLANE * (1 + 8 + 8 * 3 + 1))

//efb configs : tile x (kb x ways x fast clear x no fetch , then the binned one) , tex : kb x ways
static const u32 e_tile[3] = { 8, 16, 32 }, e_kb[4] = { 32, 64, 128, 256 }, e_ways[3] = { 1, 2, 4 };
static const u32 t_kb[5] = { 8, 16, 32, 64, 128 }, t_ways[3] = { 1, 2, 4 };
#define NE_C (4 * 3 * 2 * 2)
#define NE_T (NE_C + 1)//models a tile size , p_e + ti * NE_T
#define NE (3 * NE_T)
#define NT (5 * 3)
#define BIN_KB 4096//every tile of both planes , no conflicts (4 ways)
//the budget's configs : efb 16x16 64 kb 2 way fast clear no fetch , tex 16 kb 2 way
#define E_IDX(t, k, w, c, n) ((t) * NE_T + ((((k) * 3 + (w)) * 2 + (c)) * 2 + (n)))
#define E_BIN(t) ((t) * NE_T + NE_C)
#define E_REF E_IDX(1, 1, 1, 1, 1)
#define T_REF (1 * 3 + 1)
#define T_BREF (2 * 3 + 1)//32 kb 2 way

//per frame counters
enum
{
	F_FIELD,
	F_NF,
	F_DRAW,
	F_VTX,
	F_VB,
	F_TRI,
	F_LINE,
	F_PT,
	F_REJ,
	F_CLIP,
	F_CULL,
	F_OUT,
	F_BP,
	F_RPK,
	F_RUN,
	F_PXR,
	F_PXF,
	F_PXE,
	F_PXA,
	F_PXW,
	F_ZR,
	F_ZW,
	F_CR,
	F_CW,
	F_CPW,
	F_PXNT,
	F_NTBL,
	F_NTZ,
	F_TPX,
	F_BB16,
	F_BB32,
	F_BB64,
	F_CV16,
	F_CV32,
	F_CV64,
	F_SAMP,
	F_TAPS,
	F_TACC,
	F_TMEM,
	F_UNIQ,
	F_BANK,
	F_TLUTN,
	F_TLUTB,
	F_PREN,
	F_PREB,
	F_INV,
	F_CPX,
	F_CPT,
	F_CPB,
	F_XFBA,
	F_CLR,
	F_CLRPX,
	F_PEEK,
	F_POKE,
	F_FENCE,
	F_SEG,
	F_XFC,
	F_SUC,
	F_SCAN,
	F_EFB,
	F_TEX,
	F_EFBB,
	F_DDR,
	F_PXNTR,
	F_BANK2,
	F_CK1,
	F_CK1F,
	F_CK2,
	F_CK2F,
	F_TEXB,
	F_TINVM,
	F_TINVB,
	F_CRA,
	F_N
};
static const char* f_name[F_N] = {
	"first field", "fields", "draws", "vertices", "vertex bytes", "triangles in", "lines in", "points in",
	"tris rejected (view volume / cull all)", "tris clipped", "tris culled (back/front/zero area)", "tris out (setup)",
	"bp writes", "ring bytes packed", "ring bytes unpacked", "px rasterized", "px on field lines", "px after early z",
	"px after alpha test", "px written (color or z)", "efb z reads (px)", "efb z writes (px)", "efb color reads (px)",
	"efb color writes (px)", "efb color byte masked writes (px)", "px written w/o a texture stage", "  of them w/ a dst read (blend / logic)", "  of them w/ z compare",
	"tris w/ pixels", "tri x 16x16 tiles (bbox)", "tri x 32x32 tiles (bbox)", "tri x 64x64 tiles (bbox)",
	"tri x 16x16 tiles (covered)", "tri x 32x32 tiles (covered)", "tri x 64x64 tiles (covered)", "tex samples (px)", "tex taps", "tex l1 line accesses", "tex samples tmem", "tex unique bytes",
	"tex bank conflict clks", "tlut loads", "tlut bytes", "preloads", "preload bytes", "tex invalidates",
	"efb->xfb copies", "efb->tex copies", "copy bytes written", "xfb copy src px (largest)", "copy clears", "clear px",
	"cpu efb peeks", "cpu efb pokes", "fences (draw done , token)", "segments (barriers w/ draws before)",
	"xf host clocks (x86)", "setup host clocks (x86)", "vi scan out bytes", "efb ddr3 bytes (ref)", "tex ddr3 bytes (ref)", "efb ddr3 bytes (binned 32x32)",
	"fpga port bytes (ref)", "px rasterized w/o a texture stage", "tex bank conflict clks (2 px , 8 banks)",
	"fill clks 1 px/clk", "fill clks 1 px/clk , flat 4 px/clk", "fill clks 2 px/clk", "fill clks 2 px/clk , flat 4 px/clk",
	"tex ddr3 bytes (binned order , 32 kb 2 way)", "tex invalidates between draws of a segment", "tex invalidates (binned replay)",
	"efb color reads w/ dst alpha (px)"
};

//draw state mix
enum
{
	M_BLEND,
	M_SUB,
	M_LOGIC,
	M_ZOFF,
	M_ZRO,
	M_ZRW,
	M_EARLY,
	M_ATEST,
	M_FOG,
	M_DSTA,
	M_CPART,
	M_N
};
static const char* m_name[M_N] = { "blend", "blend subtract", "logic op", "z off", "z test only", "z test + update",
                                   "early z", "alpha test", "fog", "dst alpha", "partial color mask" };
static const char* p_name[8] = { "quads", "quads2", "triangles", "strip", "fan", "lines", "linestrip", "points" };
static const char* t_name[16] = { "i4", "i8", "ia4", "ia8", "rgb565", "rgb5a3", "rgba8", "7", "ci4", "ci8", "ci14x2",
                                  "11", "12", "13", "cmpr", "15" };
struct prf_mix
{
	u64 prim[8], nl[9], nch[3], nlit[3], ntg[9], nproj[9], nrc[3], nrt[9];
	u64 md[M_N], mt[M_N];
	u64 tfmt[16];
	u64 cfmt[17], cbyt[17];//16 : xfb
	u64 tlut[4];//<= 16 , 256 , 1024 , more entries
};
#define MIX_N (sizeof(prf_mix) / 8)

//vertex formats
#define VF_N 64
struct prf_vf
{
	u32 k[5];//vcd lo hi , vat a b c
	u32 vsz;
	u64 c[3], t[3];//draws vertices bytes , this frame / recorded
};
static prf_vf p_vf[VF_N + 1];
static u32 p_nvf;

static FILE* p_f;
static u32 p_from, p_to;
static pc_efb p_e[NE];
static pc_eq p_q[3];
static pc_tex p_t[NT], p_tb[NT];//immediate , binned order
static u64 p_le[NE][2], p_lt[NT][2], p_ltb[NT][2];//cache totals at the frame start (ddr bytes , misses)
static u64 cur[F_N];
static prf_mix p_mc, p_mt;
static bool cur_ok;
static f64 cur_s;
static u32 p_field;//the vi field now
static gx_stats_t p_gs;//gx_stats at the frame start
static u64* p_uniq;//guest ram 32 byte lines touched this frame
static f64 p_rate;
//recorded frames : counters , efb (ddr , miss) , tex (ddr , miss) , tex binned order (ddr , miss) , seconds
static u64 *r_f, *r_e, *r_t, *r_tb;
static f64* r_s;
static u32 r_n, r_cap;
//bins : the triangle now (its number) , the one that last covered each tile (16 , 32 , 64) ; draws since a barrier
#define BW(t) ((PC_EFB_W + (t) - 1) / (t))
#define BH(t) ((PC_EFB_H + (t) - 1) / (t))
static u32 p_tri, p_tpx, p_st16[BW(16) * BH(16)], p_st32[BW(32) * BH(32)], p_st64[BW(64) * BH(64)];
static bool p_segd;
//the quad now : its 32x32 bin , sample clocks a pixel (a sampler , 4 banks) and a row (2 samplers , 8 banks)
static u32 q_bin, q_pc[4], q_pp[2];
//binned texture order : the segment's line accesses , invalidates in it , one after accesses (pending)
struct prf_tl
{
	u16 bin, ep;
	u32 line;
};
static prf_tl *p_tl, *p_tls;
static u32 p_tln, p_tlcap;
static u16 p_tep;
static bool p_tinvp;
//tsc to ns
static u64 p_c0;
static std::chrono::steady_clock::time_point p_t0;

static INLINE u32 pop(u32 v)
{
	return (u32)__builtin_popcount(v);
}

static void efb_flush()
{
	for (u32 i = 0; i < 3; i++)
		pc_eq_flush(&p_q[i], p_e + i * NE_T, NE_T);
}

static void tex_inval()
{
	for (u32 i = 0; i < NT; i++)
		pc_tex_inval(&p_t[i]);
	p_tinvp = p_tinvp || p_tln;
	p_tep++;
}

//the segment's texture lines , bin by bin (a stable counting sort) into the binned order models
static void tex_replay()
{
	static u32 cnt[BW(32) * BH(32) + 1];
	u32 nb = BW(32) * BH(32), ep = 0;
	if (p_tln)
	{
		memset(cnt, 0, sizeof(cnt));
		for (u32 i = 0; i < p_tln; i++)
			cnt[p_tl[i].bin + 1]++;
		for (u32 b = 0; b < nb; b++)
			cnt[b + 1] += cnt[b];
		for (u32 i = 0; i < p_tln; i++)
			p_tls[cnt[p_tl[i].bin]++] = p_tl[i];
		for (u32 i = 0; i < p_tln; i++)
		{
			const prf_tl& e = p_tls[i];
			if (e.ep != ep)
			{
				cur[F_TINVB]++;
				for (u32 c = 0; c < NT; c++)
					pc_tex_inval(&p_tb[c]);
				ep = e.ep;
			}
			for (u32 c = 0; c < NT; c++)
				pc_tex_acc(&p_tb[c], e.line);
		}
	}
	//invalidates after the last bin's accesses : the next segment starts clean
	if (p_tep != ep)
	{
		cur[F_TINVB]++;
		for (u32 c = 0; c < NT; c++)
			pc_tex_inval(&p_tb[c]);
	}
	p_tln = 0;
	p_tep = 0;
	p_tinvp = false;
}

static void prf_sample(const tex_ctx* t, u32 map, const s32 st[4][2], u32 mask, u8 out[4][4])
{
	tex_sample(t, map, st, mask, out);
	if (!gx_prf)
		return;
	tex_taps tp;
	tex_taps_get(t, map, st, mask, &tp);
	if (tp.flags & TEX_TAP_NONE)
		return;
	mask &= 15;
	u32 np = pop(mask), sc = tp.flags & TEX_TAP_TRI ? 2 : 1;
	cur[F_SAMP] += np;
	cur[F_TAPS] += tp.n;
	p_mc.tfmt[tp.fmt & 15] += np;
	if (tp.flags & TEX_TAP_TMEM)
	{
		cur[F_TMEM] += np;
		for (u32 i = 0; i < 4; i++)
			q_pc[i] += mask >> i & 1 ? sc : 0;
		for (u32 r = 0; r < 2; r++)
			q_pp[r] += mask >> (r * 2) & 3 ? sc : 0;
		return;
	}
	u32 per = (tp.flags & TEX_TAP_LIN ? 4 : 1) * (tp.flags & TEX_TAP_TRI ? 2 : 1);
	bool two = tp.fmt == 6;
	//the quad's lines (each once) , a pixel's (4 banks : bits 0-1) , a row's (8 banks : bits 0-2)
	u32 ql[64], qn = 0, rl[2][32], rn[2] = { 0, 0 }, px = 0;
	for (u32 i = 0; i + per <= tp.n; i += per, px++)
	{
		while (px < 3 && !(mask >> px & 1))
			px++;
		u32 l[16], n = 0, bk[4] = { 0, 0, 0, 0 }, mb = 0, r = px >> 1;
		for (u32 j = 0; j < per * (two ? 2 : 1); j++)
		{
			u32 a = ((tp.a[i + (two ? j >> 1 : j)] & GX_PA_MASK) >> 5) + (two ? (j & 1) : 0);
			u32 k = 0;
			while (k < n && l[k] != a)
				k++;
			if (k < n)
				continue;
			l[n++] = a;
			if (++bk[a & 3] > mb)
				mb = bk[a & 3];
			k = 0;
			while (k < rn[r] && rl[r][k] != a)
				k++;
			if (k == rn[r])
				rl[r][rn[r]++] = a;
			k = 0;
			while (k < qn && ql[k] != a)
				k++;
			if (k == qn)
				ql[qn++] = a;
		}
		cur[F_BANK] += mb - 1;
		q_pc[px] += sc + mb - 1;
	}
	for (u32 r = 0; r < 2; r++)
		if (rn[r])
		{
			u32 bk[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, mb = 0;
			for (u32 k = 0; k < rn[r]; k++)
				if (++bk[rl[r][k] & 7] > mb)
					mb = bk[rl[r][k] & 7];
			cur[F_BANK2] += mb - 1;
			q_pp[r] += sc + mb - 1;
		}
	if (p_tinvp && qn)
	{
		cur[F_TINVM]++;
		p_tinvp = false;
	}
	if (p_tln + qn > p_tlcap)
	{
		p_tlcap = p_tlcap ? p_tlcap * 2 : 1 << 16;
		p_tl = (prf_tl*)realloc(p_tl, (size_t)p_tlcap * sizeof(prf_tl));
		p_tls = (prf_tl*)realloc(p_tls, (size_t)p_tlcap * sizeof(prf_tl));
		verify(p_tl && p_tls);
	}
	for (u32 k = 0; k < qn; k++)
	{
		u32 a = ql[k];
		if (a < (RAM_SIZE >> 5) && !(p_uniq[a >> 6] >> (a & 63) & 1))
		{
			p_uniq[a >> 6] |= 1ull << (a & 63);
			cur[F_UNIQ] += 32;
		}
		cur[F_TACC]++;
		for (u32 c = 0; c < NT; c++)
			pc_tex_acc(&p_t[c], a);
		p_tl[p_tln++] = { (u16)q_bin, p_tep, a };
	}
}

static void hooks(bool on)
{
	efb_flush();
	tex_replay();
	gx_prf = on;
	cur_ok = false;
	if (gx_be == &gx_be_sw && sw_tev)
		tev_set_sampler(sw_tev, on ? prf_sample : 0);
}

bool gx_prf_open(const char* file, u32 from, u32 to)
{
	p_f = fopen(file, "w");
	if (!p_f)
	{
		EMUWARN("gx profile: can't open %s", file);
		return false;
	}
	u32 i = 0;
	for (u32 t = 0; t < 3; t++)
		for (u32 k = 0; k < 4; k++)
			for (u32 w = 0; w < 3; w++)
				for (u32 c = 0; c < 2; c++)
					for (u32 n = 0; n < 2; n++)
					{
						pc_efb_cfg cf = { e_tile[t], e_kb[k], e_ways[w], c != 0, n != 0 };
						verify(pc_efb_init(&p_e[E_IDX(t, k, w, c, n)], &cf));
						i++;
					}
	for (u32 k = 0; k < 5; k++)
		for (u32 w = 0; w < 3; w++)
			verify(pc_tex_init(&p_t[k * 3 + w], t_kb[k], t_ways[w]) && pc_tex_init(&p_tb[k * 3 + w], t_kb[k], t_ways[w]));
	for (u32 t = 0; t < 3; t++)
	{
		pc_efb_cfg cf = { e_tile[t], BIN_KB, 4, true, true };
		verify(pc_efb_init(&p_e[E_BIN(t)], &cf));
		pc_eq_init(&p_q[t], e_tile[t]);
	}
	verify(i == NE_C * 3);
	p_c0 = gx_prf_clk();
	p_t0 = std::chrono::steady_clock::now();
	p_uniq = (u64*)calloc((RAM_SIZE >> 5) / 64, 8);
	p_from = from;
	p_to = to;
	gx_prf_en = true;
	gx_prf = false;
	memset(cur, 0, sizeof(cur));
	return true;
}

void gx_prf_draw(u32 prim, u32 vat, u32 nvtx, u32 vsz, u32 ntri, u64 clk)
{
	const u32* bp = gx_bp.bp;
	cur[F_DRAW]++;
	cur[F_XFC] += clk;
	cur[F_VTX] += nvtx;
	cur[F_VB] += (u64)nvtx * vsz;
	cur[F_OUT] += ntri;
	u32 nt = 0;
	switch (prim & 7)
	{
	case GX_PRIM_QUADS:
	case GX_PRIM_QUADS2:
		nt = nvtx / 4 * 2 + (nvtx % 4 == 3);
		break;
	case GX_PRIM_TRIS:
		nt = nvtx / 3;
		break;
	case GX_PRIM_STRIP:
	case GX_PRIM_FAN:
		nt = nvtx > 2 ? nvtx - 2 : 0;
		break;
	case GX_PRIM_LINES:
		cur[F_LINE] += nvtx / 2;
		break;
	case GX_PRIM_LINESTRIP:
		cur[F_LINE] += nvtx > 1 ? nvtx - 1 : 0;
		break;
	default:
		cur[F_PT] += nvtx;
		break;
	}
	cur[F_TRI] += nt;
	p_mc.prim[prim & 7]++;
	//xf : channels , lights , texgens
	u32 nc = gx_xf_reg(XF_NUM_COLORS) & 3, ng = gx_xf_reg(XF_NUM_TEXGENS) & 15;
	nc = nc > 2 ? 2 : nc;
	ng = ng > 8 ? 8 : ng;
	u32 lm = 0, nlit = 0, proj = 0;
	for (u32 c = 0; c < nc; c++)
	{
		bool lit = false;
		for (u32 k = 0; k < 2; k++)
		{
			u32 cc = gx_xf_reg((k ? XF_ALPHA_CTRL0 : XF_COLOR_CTRL0) + c);
			if (cc & 2)
			{
				lit = true;
				lm |= ((cc >> 2) & 15) | ((cc >> 7) & 0xF0);
			}
		}
		nlit += lit;
	}
	for (u32 i = 0; i < ng; i++)
	{
		u32 tg = gx_xf_reg(XF_TEXGEN + i);
		if (((tg >> 4) & 7) == 0 && (tg & 2))
			proj |= 1 << i;
	}
	p_mc.nl[pop(lm)]++;
	p_mc.nch[nc]++;
	p_mc.nlit[nlit]++;
	p_mc.ntg[ng]++;
	p_mc.nproj[pop(proj)]++;
	//raster attributes -> setup packet
	u32 rc = (bp[BP_GENMODE] >> 4) & 7, rt = bp[BP_GENMODE] & 15;
	rc = rc > 2 ? 2 : rc;
	rt = rt > 8 ? 8 : rt;
	p_mc.nrc[rc]++;
	p_mc.nrt[rt]++;
	u32 zm = bp[BP_ZMODE], bm = bp[BP_BLEND], fog = (bp[BP_FOG0 + 3] >> 21) & 7;
	bool persp = !(gx_xf_reg(XF_PROJ_TYPE) & 1);
	u32 pk = PK_HDR + ((zm & 1) || fog ? PK_PLANE : 0) + rc * 4 * PK_PLANE + (rt && persp ? PK_PLANE : 0);
	for (u32 i = 0; i < rt; i++)
		pk += 2 * PK_PLANE + (proj >> i & 1 ? PK_PLANE : 0);
	pk = (pk + 15) & ~15u;
	cur[F_RPK] += (u64)ntri * pk;
	cur[F_RUN] += (u64)ntri * ((PK_MAX + 15) & ~15u);
	//modes
	u32 fmt = bp[BP_PE_CTRL] & 7, full = fmt == SW_PF_RGB565 ? 0xFFFF : 0xFFFFFF;
	u32 cm = fmt == SW_PF_RGBA6 ? 0xFFFFC0 : full, am = fmt == SW_PF_RGBA6 ? 0x3F : 0;
	u32 wm = ((bm >> 3) & 1 ? cm : 0) | ((bm >> 4) & 1 ? am : 0);
	u32 at = bp[BP_ALPHA_TEST];
	bool md[M_N] = { (bm & 1) != 0, (bm >> 11 & 1) != 0, (bm >> 1 & 1) != 0, !(zm & 1), (zm & 1) && !(zm >> 4 & 1),
	                 (zm & 1) && (zm >> 4 & 1), (bp[BP_PE_CTRL] >> 6 & 1) != 0,
	                 !(((at >> 16) & 7) == 7 && ((at >> 19) & 7) == 7 && ((at >> 22) & 3) < 2), fog != 0,
	                 (bp[BP_CONST_ALPHA] >> 8 & 1) != 0, wm && wm != full };
	for (u32 i = 0; i < M_N; i++)
		if (md[i])
		{
			p_mc.md[i]++;
			p_mc.mt[i] += ntri;
		}
	//vertex format
	u32 k[5] = { gx_cpr.vcd[0], gx_cpr.vcd[1], gx_cpr.vat[vat & 7][0], gx_cpr.vat[vat & 7][1], gx_cpr.vat[vat & 7][2] };
	u32 i = 0;
	while (i < p_nvf && memcmp(p_vf[i].k, k, sizeof(k)))
		i++;
	if (i == p_nvf && p_nvf < VF_N)
	{
		memcpy(p_vf[i].k, k, sizeof(k));
		p_vf[i].vsz = vsz;
		p_nvf++;
	}
	prf_vf* v = &p_vf[i < p_nvf ? i : VF_N];
	v->c[0]++;
	v->c[1] += nvtx;
	v->c[2] += (u64)nvtx * vsz;
}

//block bytes of an efb -> texture copy , w x h source pixels
static u32 copy_tex_bytes(u32 ctrl, bool z, u32 w, u32 h)
{
	u32 tf = (ctrl >> 4) & 7;
	if (z)
		tf |= ctrl & 8;
	if (z && tf == 3)
		tf = 11;
	if ((ctrl >> 9) & 1)
	{
		w = (w + 1) >> 1;
		h = (h + 1) >> 1;
	}
	u32 bw = 4, bh = 4, bb = 32;
	if (tf == 0)
		bw = 8, bh = 8;
	else if (tf == 1 || tf == 2 || tf == 7 || (tf >= 8 && tf <= 10))
		bw = 8;
	else if (tf == 6)
		bb = 64;
	return ((w + bw - 1) / bw) * ((h + bh - 1) / bh) * bb;
}

static void frame_end(bool ok);

//a barrier : the queued quads into the models , a binning engine's segment ends
static void seg_end(bool zdead)
{
	efb_flush();
	tex_replay();
	if (p_segd)
		cur[F_SEG]++;
	p_segd = false;
	for (u32 t = 0; t < 3; t++)
		pc_efb_flush(&p_e[E_BIN(t)], zdead);
}

static void copy(const u32* bp)
{
	u32 ctrl = bp[BP_COPY];
	u32 x0 = bp[BP_COPY_SRC] & 0x3FE, y0 = (bp[BP_COPY_SRC] >> 10) & 0x3FF;
	u32 w = (bp[BP_COPY_SIZE] & 0x3FF) + 1, h = ((bp[BP_COPY_SIZE] >> 10) & 0x3FF) + 1;
	bool z = (bp[BP_PE_CTRL] & 7) == SW_PF_Z24, xfb = (ctrl >> 14) & 1;
	//a clear of z after it : the binned efb doesn't write z back (ZDEAD , the clear's rect taken as the efb's) , but
	//for a copy of z
	seg_end(((ctrl >> 11) & 1) && ((bp[BP_ZMODE] >> 4) & 1) && !z);
	for (u32 i = 0; i < NE; i++)
		pc_efb_copy(&p_e[i], z, x0, y0, x0 + w - 1, y0 + h - 1);
	u32 b, slot;
	if (xfb)
	{
		u32 s = (ctrl >> 10) & 1 ? bp[BP_COPY_YSCALE] & 0x1FF : 256;
		u32 lines = s ? (h - 1) * 256 / s + 1 : h;
		b = ((w + 15) & ~15u) * 2 * lines;
		slot = 16;
		cur[F_CPX]++;
		//the largest (a game may copy the same efb to both xfbs)
		cur[F_XFBA] = w * h > cur[F_XFBA] ? w * h : cur[F_XFBA];
	}
	else
	{
		b = copy_tex_bytes(ctrl, z, w, h);
		slot = ((ctrl >> 4) & 7) | (z ? ctrl & 8 : 0);
		cur[F_CPT]++;
	}
	cur[F_CPB] += b;
	p_mc.cfmt[slot]++;
	p_mc.cbyt[slot] += b;
	if ((ctrl >> 11) & 1)
	{
		u32 x1 = x0 + ((w - 1) | 3), y1 = y0 + h - 1;
		//color w/o alpha (or the other way) in rgba6 : byte masked , not a fast clear
		bool cu = (bp[BP_BLEND] >> 3) & 1, au = (bp[BP_BLEND] >> 4) & 1, zw = (bp[BP_ZMODE] >> 4) & 1;
		bool c = cu || au, part = (bp[BP_PE_CTRL] & 7) == SW_PF_RGBA6 && cu != au;
		cur[F_CLR]++;
		cur[F_CLRPX] += (u64)(x1 - x0 + 1) * h;
		for (u32 i = 0; i < NE; i++)
		{
			if (c)
				pc_efb_clear(&p_e[i], 0, x0, y0, x1, y1, part);
			if (zw)
				pc_efb_clear(&p_e[i], 1, x0, y0, x1, y1, false);
		}
	}
	tex_inval();
	//a frame ends at its xfb copy (another copy of the same efb , w/o draws , goes to the next one , more copies in a
	//field are one frame)
	if (xfb && cur[F_DRAW] && cur[F_NF])
		frame_end(true);
}

void gx_prf_bp(const gx_snap* st, u32 reg)
{
	const u32* bp = st->bp;
	switch (reg)
	{
	case BP_COPY:
		copy(bp);
		break;
	case BP_PRELOAD: {
		u32 v = bp[BP_PRELOAD], cnt = v & 0x7FFF, ty = (v >> 15) & 3;
		cur[F_PREN]++;
		cur[F_PREB] += cnt * (ty == 3 ? 64 : 32);
		tex_inval();
		break;
	}
	case BP_TLUT_LOAD: {
		u32 b = ((bp[BP_TLUT_LOAD] >> 10) & 0x7FF) * 32, n = b / 2;
		cur[F_TLUTN]++;
		cur[F_TLUTB] += b;
		p_mc.tlut[n <= 16 ? 0 : n <= 256    ? 1
		                        : n <= 1024 ? 2
		                                    : 3]++;
		tex_inval();
		break;
	}
	case BP_TEX_INVAL:
		cur[F_INV]++;
		tex_inval();
		break;
	case BP_DRAW_DONE:
	case BP_TOKEN:
	case BP_TOKEN_INT:
		cur[F_FENCE]++;
		seg_end(false);
		break;
	}
}

void gx_prf_efb(bool w)
{
	cur[w ? F_POKE : F_PEEK]++;
	seg_end(false);
}

void gx_prf_prim(const gx_prim* p, u32 n, u64 clk)
{
	cur[F_SUC] += clk;
	if (!n)
		return;
	p_tri++;
	p_segd = true;
	for (u32 i = 0; i < n; i++)
	{
		u64 b16 = (u64)(p[i].x1 / 16 - p[i].x0 / 16 + 1) * (p[i].y1 / 16 - p[i].y0 / 16 + 1);
		u64 b32 = (u64)(p[i].x1 / 32 - p[i].x0 / 32 + 1) * (p[i].y1 / 32 - p[i].y0 / 32 + 1);
		u64 b64 = (u64)(p[i].x1 / 64 - p[i].x0 / 64 + 1) * (p[i].y1 / 64 - p[i].y0 / 64 + 1);
		cur[F_BB16] += b16;
		cur[F_BB32] += b32;
		cur[F_BB64] += b64;
	}
}

//the triangle now covers the tile b of a stamp array : counted once
static INLINE u32 cover(u32* st, u32 b)
{
	if (st[b] == p_tri)
		return 0;
	st[b] = p_tri;
	return 1;
}

//pixels of this state w/o a texture stage
static bool untextured(const u32* bp)
{
	u32 n = ((bp[BP_GENMODE] >> 10) & 15) + 1;
	for (u32 i = 0; i < n; i++)
		if ((bp[BP_TEV_ORDER + i / 2] >> ((i & 1) * 12 + 6)) & 1)
			return false;
	return true;
}

//pixels written w/ this blend / logic op read the efb color (blend wins over logic , bit 11 does nothing : sw_pe.cpp)
static bool dst_read(const sw_pe_t& p)
{
	if (p.blend)
		return p.df != 0 || p.sf == 2 || p.sf == 3 || p.sf == 6 || p.sf == 7;
	if (p.logic)
		return p.lop != 0 && p.lop != 3 && p.lop != 12 && p.lop != 15;
	return false;
}

void gx_prf_quad(gx_quad* q)
{
	u32 x = (u32)q->x, y = (u32)q->y, cov = q->mask, m[4];
	q_bin = (y < PC_EFB_H ? y >> 5 : BH(32) - 1) * BW(32) + (x < PC_EFB_W ? x >> 5 : BW(32) - 1);
	memset(q_pc, 0, sizeof(q_pc));
	memset(q_pp, 0, sizeof(q_pp));
	sw_pe_quad_t(q, m);
	const sw_pe_t& p = sw_ds0.pe;
	bool nt = untextured(gx_bp.bp);
	cur[F_PXR] += pop(cov);
	cur[F_PXF] += pop(m[0]);
	cur[F_PXE] += pop(m[1]);
	cur[F_PXA] += pop(m[2]);
	cur[F_PXW] += p.wmask || (p.zen && p.zupd) ? pop(m[3]) : 0;
	if (cov)
	{
		u32 c1 = 0, c2 = 0;
		for (u32 i = 0; i < 4; i++)
			c1 += cov >> i & 1 ? (q_pc[i] > 1 ? q_pc[i] : 1) : 0;
		for (u32 r = 0; r < 2; r++)
			c2 += cov >> (r * 2) & 3 ? (q_pp[r] > 1 ? q_pp[r] : 1) : 0;
		cur[F_CK1] += c1;
		cur[F_CK2] += c2;
		cur[F_CK1F] += nt ? 1 : c1;
		cur[F_CK2F] += nt ? 1 : c2;
		cur[F_PXNTR] += nt ? pop(cov) : 0;
	}
	//the update bits mask whole channels : at 4 bytes a pixel a byte masked write
	u32 full = p.fmt == SW_PF_RGB565 ? 0xFFFF : p.fmt == SW_PF_RGBA6 ? 0xFFFFFF
	                                                                 : p.wmask & 0xFFFFFF;
	bool zrd = p.zen && p.zfunc != 0 && p.zfunc != 7;
	u32 zr = zrd ? (p.early ? m[0] : m[2]) : 0, zw = p.zen && p.zupd ? (p.early ? m[1] : m[3]) : 0;
	u32 cw = p.wmask ? m[3] : 0, cr = dst_read(p) ? cw : 0, cp = p.wmask != full ? cw : 0;
	cw &= ~cp;
	cur[F_ZR] += pop(zr);
	cur[F_ZW] += pop(zw);
	cur[F_CR] += pop(cr);
	//rgba6 , a dst alpha blend factor or the alpha written : the reads that need the alpha byte (else rgb)
	if (cr && p.fmt == SW_PF_RGBA6 && ((p.wmask & 0x3F) || (p.blend && (p.sf >= 6 || p.df >= 6))))
		cur[F_CRA] += pop(cr);
	cur[F_CW] += pop(cw | cp);
	cur[F_CPW] += pop(cp);
	if (m[3] && nt)
	{
		cur[F_PXNT] += pop(m[3]);
		cur[F_NTBL] += pop(cr);
		cur[F_NTZ] += p.zen ? pop(m[3]) : 0;
	}
	if (cov)
	{
		if (p_tpx != p_tri)
		{
			p_tpx = p_tri;
			cur[F_TPX]++;
		}
		cur[F_CV16] += cover(p_st16, (y / 16) * BW(16) + x / 16);
		cur[F_CV32] += cover(p_st32, (y / 32) * BW(32) + x / 32);
		cur[F_CV64] += cover(p_st64, (y / 64) * BW(64) + x / 64);
	}
	for (u32 t = 0; t < 3; t++)
	{
		pc_eq_quad(&p_q[t], p_e + t * NE_T, NE_T, 1, x, y, zr, zw, 0);
		pc_eq_quad(&p_q[t], p_e + t * NE_T, NE_T, 0, x, y, cr, cw, cp);
	}
}

static void frame_end(bool ok)
{
	u64 ed[NE][2], td[NT][2], tb[NT][2];
	efb_flush();
	for (u32 i = 0; i < NE; i++)
	{
		const pc_stat& s = p_e[i].s;
		u64 d = s.fill + s.wb + s.crd;
		ed[i][0] = d - p_le[i][0];
		ed[i][1] = s.miss - p_le[i][1];
		p_le[i][0] = d;
		p_le[i][1] = s.miss;
	}
	for (u32 i = 0; i < NT; i++)
	{
		const pc_stat& s = p_t[i].s;
		td[i][0] = s.fill - p_lt[i][0];
		td[i][1] = s.miss - p_lt[i][1];
		p_lt[i][0] = s.fill;
		p_lt[i][1] = s.miss;
		const pc_stat& b = p_tb[i].s;
		tb[i][0] = b.fill - p_ltb[i][0];
		tb[i][1] = b.miss - p_ltb[i][1];
		p_ltb[i][0] = b.fill;
		p_ltb[i][1] = b.miss;
	}
	cur[F_BP] = gx_stats.bp_writes - p_gs.bp_writes;
	cur[F_REJ] = gx_stats.tris_rej - p_gs.tris_rej;
	cur[F_CLIP] = gx_stats.tris_clip - p_gs.tris_clip;
	cur[F_CULL] = gx_stats.tris_cull - p_gs.tris_cull;
	p_gs = gx_stats;
	cur[F_EFB] = ed[E_REF][0];
	cur[F_EFBB] = ed[E_BIN(2)][0];
	cur[F_TEX] = td[T_REF][0];
	cur[F_TEXB] = tb[T_BREF][0];
	cur[F_DDR] = cur[F_RPK] + cur[F_BP] * 4 + cur[F_CPB] + cur[F_SCAN] + cur[F_EFB] + cur[F_TEX] + cur[F_TLUTB] + cur[F_PREB];
	bool rec = ok && cur_ok && cur[F_FIELD] >= p_from && (!p_to || p_field < p_to);
	if (rec)
	{
		if (r_n == r_cap)
		{
			r_cap = r_cap ? r_cap * 2 : 256;
			r_f = (u64*)realloc(r_f, (size_t)r_cap * F_N * 8);
			r_e = (u64*)realloc(r_e, (size_t)r_cap * NE * 2 * 8);
			r_t = (u64*)realloc(r_t, (size_t)r_cap * NT * 2 * 8);
			r_tb = (u64*)realloc(r_tb, (size_t)r_cap * NT * 2 * 8);
			r_s = (f64*)realloc(r_s, (size_t)r_cap * sizeof(f64));
			verify(r_f && r_e && r_t && r_tb && r_s);
		}
		memcpy(r_f + (size_t)r_n * F_N, cur, sizeof(cur));
		memcpy(r_e + (size_t)r_n * NE * 2, ed, sizeof(ed));
		memcpy(r_t + (size_t)r_n * NT * 2, td, sizeof(td));
		memcpy(r_tb + (size_t)r_n * NT * 2, tb, sizeof(tb));
		r_s[r_n++] = cur_s;
		u64* a = (u64*)&p_mt;
		const u64* b = (const u64*)&p_mc;
		for (u32 i = 0; i < MIX_N; i++)
			a[i] += b[i];
		for (u32 i = 0; i <= VF_N; i++)
			for (u32 j = 0; j < 3; j++)
				p_vf[i].t[j] += p_vf[i].c[j];
	}
	memset(cur, 0, sizeof(cur));
	memset(&p_mc, 0, sizeof(p_mc));
	for (u32 i = 0; i <= VF_N; i++)
		memset(p_vf[i].c, 0, sizeof(p_vf[i].c));
	memset(p_uniq, 0, (RAM_SIZE >> 5) / 8);
	cur[F_FIELD] = p_field;
	cur_s = 0;
	cur_ok = true;
}

void gx_prf_field(const vo_field* f, u32 field)
{
	bool on = field + WARM >= p_from && (!p_to || field < p_to);
	p_field = field;
	if (on != gx_prf)
	{
		hooks(on);
		memset(cur, 0, sizeof(cur));
		cur[F_FIELD] = field;
		p_gs = gx_stats;
	}
	if (!gx_prf)
		return;
	if (f->rate_mhz)
	{
		cur_s += 1000.0 / f->rate_mhz;
		p_rate = f->rate_mhz / 1000.0;
	}
	cur[F_NF]++;
	cur[F_SCAN] += f->width * 2 * f->height;
	//no xfb copy for 60 fields (loading) : dropped
	if (cur[F_NF] >= 60)
		frame_end(false);
}

//report

static int cmp64(const void* a, const void* b)
{
	u64 x = *(const u64*)a, y = *(const u64*)b;
	return x < y ? -1 : x > y;
}

struct st3
{
	f64 mean;
	u64 p95, max;
};
static st3 stat(const u64* v, u32 stride)
{
	st3 r = { 0, 0, 0 };
	if (!r_n)
		return r;
	u64* t = (u64*)malloc(r_n * 8);
	f64 s = 0;
	for (u32 i = 0; i < r_n; i++)
	{
		t[i] = v[(size_t)i * stride];
		s += t[i];
	}
	qsort(t, r_n, 8, cmp64);
	r.mean = s / r_n;
	r.p95 = t[(r_n * 95 + 99) / 100 - 1];
	r.max = t[r_n - 1];
	free(t);
	return r;
}

static void pct_row(FILE* o, const char* name, const u64* v, u32 n, const char** names)
{
	u64 s = 0;
	for (u32 i = 0; i < n; i++)
		s += v[i];
	fprintf(o, "  %-22s", name);
	for (u32 i = 0; i < n; i++)
		if (v[i])
		{
			if (names)
				fprintf(o, " %s %.1f%%", names[i], 100.0 * v[i] / s);
			else
				fprintf(o, " %u: %.1f%%", i, 100.0 * v[i] / s);
		}
	fprintf(o, "\n");
}

static void vf_desc(const u32* k, char* o)
{
	static const char* md[4] = { "", "d", "i8", "i16" };
	o[0] = 0;
	u32 lo = k[0], hi = k[1];
	if (VCD_PNMTXIDX(lo))
		strcat(o, "pnmtx ");
	u32 tm = 0;
	for (u32 i = 0; i < 8; i++)
		tm += VCD_TEXMTXIDX(lo, i);
	if (tm)
		sprintf(o + strlen(o), "texmtx%u ", tm);
	const char* nm[4] = { "pos", "nrm", "clr0", "clr1" };
	u32 t[4] = { VCD_POS(lo), VCD_NRM(lo), VCD_CLR0(lo), VCD_CLR1(lo) };
	for (u32 i = 0; i < 4; i++)
		if (t[i])
			sprintf(o + strlen(o), "%s:%s ", nm[i], md[t[i]]);
	for (u32 i = 0; i < 8; i++)
		if (VCD_TEX(hi, i))
			sprintf(o + strlen(o), "tex%u:%s ", i, md[VCD_TEX(hi, i)]);
}

static void report(FILE* o)
{
	f64 secs = 0;
	u64 nf = 0;
	for (u32 i = 0; i < r_n; i++)
	{
		secs += r_s[i];
		nf += r_f[(size_t)i * F_N + F_NF];
	}
	f64 fps = secs > 0 ? r_n / secs : 0;
	fprintf(o, "nullGC gx profile\n");
	fprintf(o, "window : fields %u-%u , %u frames recorded over %llu fields (%.2f s) , field rate %.3f Hz , %.2f fields a frame "
	           "-> %.2f fps\n",
	        p_from, p_to, r_n, (unsigned long long)nf, secs, p_rate, r_n ? (f64)nf / r_n : 0.0, fps);
	fprintf(o, "frame : the draws up to an efb->xfb copy (+ copies w/o draws after it) . per second = per frame x %.2f fps (frames / the "
	           "fields' time)\n",
	        fps);
	fprintf(o, "ring packet : packed %u byte header + %u a plane (z , r g b a per color , s t [q projective] per texcoord , "
	           "1/w) , 16 byte units ; unpacked %u ; + 4 a bp write\n",
	        PK_HDR, PK_PLANE, (PK_MAX + 15) & ~15u);
	fprintf(o, "fpga port bytes (ref) : ring (packed + bp) + copy writes + vi scan out + efb (ref) + tex l1 fills (ref) + tlut + "
	           "preload\n");
	fprintf(o, "ref configs : efb %ux%u tiles %u kb %u way fast clear no fetch ; tex l1 %u kb %u way 32 byte lines\n\n",
	        e_tile[1], e_tile[1], e_kb[1], e_ways[1], t_kb[1], t_ways[1]);

	//per frame
	static const u32 col[] = { F_FIELD, F_NF, F_DRAW, F_VTX, F_TRI, F_OUT, F_RPK, F_PXR, F_PXW, F_SAMP, F_UNIQ, F_CPB, F_EFB, F_TEX, F_DDR };
	static const char* hd[] = { "field", "nf", "draws", "verts", "tri_in", "tri_out", "ring_pk", "px_rast", "px_wr",
	                            "tex_smp", "tex_uniq", "copy_b", "efb_ddr", "tex_ddr", "port_b" };
	const u32 nc = sizeof(col) / sizeof(col[0]);
	fprintf(o, "per frame\n%6s", "frame");
	for (u32 c = 0; c < nc; c++)
		fprintf(o, " %9s", hd[c]);
	fprintf(o, " %6s\n", "ovdraw");
	for (u32 i = 0; i < r_n; i++)
	{
		const u64* f = r_f + (size_t)i * F_N;
		fprintf(o, "%6u", i);
		for (u32 c = 0; c < nc; c++)
			fprintf(o, " %9llu", (unsigned long long)f[col[c]]);
		fprintf(o, " %6.2f\n", f[F_XFBA] ? (f64)f[F_PXW] / f[F_XFBA] : 0.0);
	}

	//summary
	fprintf(o, "\nsummary (per frame : mean p95 max ; per second : mean max)\n");
	fprintf(o, "  %-40s %12s %12s %12s %14s %14s\n", "", "mean", "p95", "max", "mean/s", "max/s");
	for (u32 k = F_NF; k < F_N; k++)
	{
		st3 s = stat(r_f + k, F_N);
		fprintf(o, "  %-40s %12.1f %12llu %12llu %14.0f %14.0f\n", f_name[k], s.mean, (unsigned long long)s.p95,
		        (unsigned long long)s.max, s.mean * fps, s.max * fps);
	}
	u64 t[F_N];
	memset(t, 0, sizeof(t));
	for (u32 i = 0; i < r_n; i++)
		for (u32 k = 0; k < F_N; k++)
			t[k] += r_f[(size_t)i * F_N + k];
	fprintf(o, "  ratios : ring packed %.1f b/tri , clipped %.2f%% , culled %.1f%% of tris in , overdraw %.2f , early z kill %.1f%% , "
	           "alpha kill %.1f%% , taps/sample %.2f , bank conflict clks/sample %.3f\n",
	        t[F_OUT] ? (f64)t[F_RPK] / t[F_OUT] : 0.0, t[F_TRI] ? 100.0 * t[F_CLIP] / t[F_TRI] : 0.0,
	        t[F_TRI] ? 100.0 * t[F_CULL] / t[F_TRI] : 0.0, t[F_XFBA] ? (f64)t[F_PXW] / t[F_XFBA] : 0.0,
	        t[F_PXF] ? 100.0 * (t[F_PXF] - t[F_PXE]) / t[F_PXF] : 0.0, t[F_PXE] ? 100.0 * (t[F_PXE] - t[F_PXA]) / t[F_PXE] : 0.0,
	        t[F_SAMP] ? (f64)t[F_TAPS] / t[F_SAMP] : 0.0, t[F_SAMP] ? (f64)t[F_BANK] / t[F_SAMP] : 0.0);

	//mixes
	fprintf(o, "\nmix (whole window)\n");
	pct_row(o, "draws by primitive", p_mt.prim, 8, p_name);
	pct_row(o, "draws by lights used", p_mt.nl, 9, 0);
	pct_row(o, "draws by xf channels", p_mt.nch, 3, 0);
	pct_row(o, "draws by lit channels", p_mt.nlit, 3, 0);
	pct_row(o, "draws by texgens", p_mt.ntg, 9, 0);
	pct_row(o, "draws by projective tg", p_mt.nproj, 9, 0);
	pct_row(o, "draws by raster colors", p_mt.nrc, 3, 0);
	pct_row(o, "draws by raster tcs", p_mt.nrt, 9, 0);
	pct_row(o, "tex samples by format", p_mt.tfmt, 16, t_name);
	u64 dr = 0;
	for (u32 i = 0; i < 8; i++)
		dr += p_mt.prim[i];
	fprintf(o, "  %-22s", "modes (draws , tris)");
	for (u32 i = 0; i < M_N; i++)
		fprintf(o, " %s %.1f%% %.1f%% ;", m_name[i], dr ? 100.0 * p_mt.md[i] / dr : 0.0, t[F_OUT] ? 100.0 * p_mt.mt[i] / t[F_OUT] : 0.0);
	fprintf(o, "\n  %-22s", "efb copies (n , bytes)");
	for (u32 i = 0; i < 17; i++)
		if (p_mt.cfmt[i])
			fprintf(o, " %s%u %llu %llu ;", i == 16 ? "xfb" : "tf", i == 16 ? 0 : i, (unsigned long long)p_mt.cfmt[i],
			        (unsigned long long)p_mt.cbyt[i]);
	fprintf(o, "\n  %-22s <=16 %llu , <=256 %llu , <=1024 %llu , more %llu\n", "tlut loads (entries)", (unsigned long long)p_mt.tlut[0],
	        (unsigned long long)p_mt.tlut[1], (unsigned long long)p_mt.tlut[2], (unsigned long long)p_mt.tlut[3]);
	fprintf(o, "  vertex formats (by bytes) :\n");
	for (u32 n = 0; n < 12; n++)
	{
		s32 b = -1;
		for (u32 i = 0; i <= VF_N; i++)
			if (p_vf[i].t[2] && (b < 0 || p_vf[i].t[2] > p_vf[b].t[2]))
				b = (s32)i;
		if (b < 0)
			break;
		prf_vf* v = &p_vf[b];
		char d[256];
		if (b == VF_N)
			strcpy(d, "(others)");
		else
			vf_desc(v->k, d);
		fprintf(o, "    %3u b/vtx draws %8llu verts %10llu bytes %11llu  %s\n", v->vsz, (unsigned long long)v->t[0],
		        (unsigned long long)v->t[1], (unsigned long long)v->t[2], d);
		v->t[2] = 0;
	}

	//caches
	fprintf(o, "\nefb tile cache (color + z lines , 4 bytes a pixel ; ddr3 = fills + write backs + copy reads)\n");
	fprintf(o, "  %4s %4s %4s %4s %7s %10s %12s %12s %12s %10s %10s\n", "tile", "kb", "ways", "fclr", "nofetch", "miss/fr",
	        "ddr mean", "ddr p95", "ddr max", "MB/s mean", "MB/s max");
	for (u32 i = 0; i < NE; i++)
	{
		const pc_efb_cfg& c = p_e[i].c;
		st3 d = stat(r_e + i * 2, NE * 2), m = stat(r_e + i * 2 + 1, NE * 2);
		fprintf(o, "  %4u %4u %4u %4u %7u %10.0f %12.0f %12llu %12llu %10.1f %10.1f\n", c.tile, c.kb, c.ways, c.fclr, c.nofetch, m.mean,
		        d.mean, (unsigned long long)d.p95, (unsigned long long)d.max, d.mean * fps / 1e6, d.max * fps / 1e6);
	}
	st3 ta = stat(r_f + F_TACC, F_N);
	for (u32 b = 0; b < 2; b++)
	{
		fprintf(o, "\ntexture l1 , %s (32 byte lines of guest ram , invalidated at tex invalidate / efb copy / tlut load / preload%s)\n",
		        b ? "binned order (32x32 bins replayed at the segment end)" : "immediate order", b ? " , per bin" : "");
		fprintf(o, "  %4s %4s %12s %10s %7s %12s %12s %12s %10s %10s\n", "kb", "ways", "acc/fr", "miss/fr", "hit%", "ddr mean",
		        "ddr p95", "ddr max", "MB/s mean", "MB/s max");
		const u64* rt = b ? r_tb : r_t;
		for (u32 i = 0; i < NT; i++)
		{
			st3 d = stat(rt + i * 2, NT * 2), m = stat(rt + i * 2 + 1, NT * 2);
			fprintf(o, "  %4u %4u %12.0f %10.0f %7.2f %12.0f %12llu %12llu %10.1f %10.1f\n", p_t[i].kb, p_t[i].ways, ta.mean, m.mean,
			        ta.mean > 0 ? 100.0 * (1 - m.mean / ta.mean) : 0.0, d.mean, (unsigned long long)d.p95, (unsigned long long)d.max,
			        d.mean * fps / 1e6, d.max * fps / 1e6);
		}
	}

	//budget
	fprintf(o, "\nfpga port budget (ref configs , MB/s at %.2f fps : mean , p95 frame , max frame)\n", fps);
	static const u32 bk[] = { F_RPK, F_BP, F_CPB, F_SCAN, F_EFB, F_TEX, F_TLUTB, F_PREB, F_DDR };
	static const char* bn[] = { "ring packed (fpga read)", "ring bp writes (x4 bytes)", "efb copy writes", "vi scan out",
	                            "efb tile cache", "texture l1 fills", "tlut loads", "tmem preloads", "total" };
	for (u32 i = 0; i < sizeof(bk) / sizeof(bk[0]); i++)
	{
		st3 s = stat(r_f + bk[i], F_N);
		f64 k = bk[i] == F_BP ? 4 : 1;
		fprintf(o, "  %-28s %10.1f %10.1f %10.1f\n", bn[i], k * s.mean * fps / 1e6, k * s.p95 * fps / 1e6, k * s.max * fps / 1e6);
	}
	st3 s = stat(r_f + F_DDR, F_N);
	fprintf(o, "  share of 1.0 / 1.3 GB/s usable : mean %.1f%% / %.1f%% , max frame %.1f%% / %.1f%%\n", s.mean * fps / 1e7,
	        s.mean * fps / 1.3e7, s.max * fps / 1e7, s.max * fps / 1.3e7);
	st3 px = stat(r_f + F_PXR, F_N);
	fprintf(o, "  raster at 1 px/clk , 100 MHz : %.1f%% busy mean , %.1f%% max frame (px rasterized x fps / 1e8)\n", px.mean * fps / 1e6,
	        px.max * fps / 1e6);
	static const u32 ck[] = { F_CK1, F_CK1F, F_CK2, F_CK2F };
	static const char* ckn[] = { "1 px/clk (a sampler , 4 banks)", "1 px/clk , flat at 4 px/clk", "2 px/clk (2 samplers , 8 banks)",
	                             "2 px/clk , flat at 4 px/clk" };
	for (u32 i = 0; i < 4; i++)
	{
		st3 c = stat(r_f + ck[i], F_N);
		fprintf(o, "  fill w/ texture clocks , %-30s : %.1f%% busy at 100 MHz mean , %.1f%% max frame\n", ckn[i], c.mean * fps / 1e6,
		        c.max * fps / 1e6);
	}
	st3 u = stat(r_f + F_RUN, F_N);
	fprintf(o, "  ring unpacked instead : %.1f MB/s mean , %.1f max frame ; the a9 writes the ring too (same bytes again on the "
	           "shared ddr3)\n",
	        u.mean * fps / 1e6, u.max * fps / 1e6);

	//binning : the efb of a binning engine (32x32) , the packets read once per bbox tile
	fprintf(o, "\nbinned 32x32 instead of the tile cache (MB/s : mean , max frame of the efb ; ring x bbox tiles a tri)\n");
	st3 eb = stat(r_f + F_EFBB, F_N), er = stat(r_f + F_EFB, F_N), rp = stat(r_f + F_RPK, F_N);
	f64 rb = t[F_OUT] ? (f64)t[F_BB32] / t[F_OUT] : 0;
	fprintf(o, "  efb binned                   %10.1f %10.1f\n", eb.mean * fps / 1e6, eb.max * fps / 1e6);
	fprintf(o, "  ring packed x %.2f            %10.1f\n", rb, rp.mean * rb * fps / 1e6);
	fprintf(o, "  total                        %10.1f   (ref total %.1f , - tile cache %.1f - ring %.1f + these)\n",
	        (s.mean - er.mean + eb.mean + rp.mean * (rb - 1)) * fps / 1e6, s.mean * fps / 1e6, er.mean * fps / 1e6, rp.mean * fps / 1e6);
	fprintf(o, "  bins a tri out : bbox 16 %.2f , 32 %.2f , 64 %.2f ; covered 16 %.2f , 32 %.2f , 64 %.2f ; tris w/ pixels %.1f%%\n",
	        t[F_OUT] ? (f64)t[F_BB16] / t[F_OUT] : 0.0, rb, t[F_OUT] ? (f64)t[F_BB64] / t[F_OUT] : 0.0,
	        t[F_TPX] ? (f64)t[F_CV16] / t[F_TPX] : 0.0, t[F_TPX] ? (f64)t[F_CV32] / t[F_TPX] : 0.0,
	        t[F_TPX] ? (f64)t[F_CV64] / t[F_TPX] : 0.0, t[F_OUT] ? 100.0 * t[F_TPX] / t[F_OUT] : 0.0);

	//host times (x86 , this machine , not an a9)
	u64 dc = gx_prf_clk() - p_c0;
	f64 ns = std::chrono::duration<f64, std::nano>(std::chrono::steady_clock::now() - p_t0).count();
	f64 cn = dc ? ns / dc : 0;
	fprintf(o, "\nhost (x86 , this machine , tsc %.3f GHz , caches polluted by the models) : xf %.1f ns a vertex , %.1f ns a tri "
	           "in ; setup %.1f ns a tri out\n",
	        cn > 0 ? 1 / cn : 0.0, t[F_VTX] ? cn * t[F_XFC] / t[F_VTX] : 0.0, t[F_TRI] ? cn * t[F_XFC] / t[F_TRI] : 0.0,
	        t[F_OUT] ? cn * t[F_SUC] / t[F_OUT] : 0.0);
}

void gx_prf_close()
{
	if (!gx_prf_en)
		return;
	if (gx_prf)
		hooks(false);
	report(p_f);
	fclose(p_f);
	p_f = 0;
	for (u32 i = 0; i < NE; i++)
		pc_efb_free(&p_e[i]);
	for (u32 i = 0; i < NT; i++)
	{
		pc_tex_free(&p_t[i]);
		pc_tex_free(&p_tb[i]);
	}
	free(p_uniq);
	free(p_tl);
	free(p_tls);
	p_tl = p_tls = 0;
	p_tln = p_tlcap = 0;
	free(r_f);
	free(r_e);
	free(r_t);
	free(r_tb);
	free(r_s);
	p_uniq = 0;
	r_f = r_e = r_t = r_tb = 0;
	r_s = 0;
	r_n = r_cap = 0;
	gx_prf_en = gx_prf = false;
}
