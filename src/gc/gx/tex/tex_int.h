#pragma once
#include "types.h"

//tex module internals (tex.cpp , tex_dec.cpp)

//tmem : 1mb , one array of words , word i holds tmem bytes 4i..4i+3 as a be value (the u32 a g_r32 gives) ,
//so ram -> tmem loads and the decoders never swap bytes . byte addresses wrap at 1mb
//0x00000-0x7FFFF is the "even" half , 0x80000-0xFFFFF the "odd" half , the tlut lines are the odd half
//tlut (measured , docs/hw/GX_PIXEL.md) : 16384 lines of 32 bytes , a tlut load writes one 16 bit entry a line , 16 times .
//a lookup reads line (base << 4 | idx) & 0x3FFF (or-ed , not added) , the 16 bit word (x & 1) * 3 + (y & 1) * 12 of
//it (x , y : the texel , all the same after a tlut load , the word seen after a cache fill wrote the line)
#define TEX_TMEM_SIZE 0x100000
#define TEX_TMEM_MASK (TEX_TMEM_SIZE - 1)
#define TEX_TLUT_BASE 0x80000
#define TEX_TLUT_LINES 0x4000
extern u32 tex_tmem[TEX_TMEM_SIZE / 4];

//the tmem byte address of palette entry idx of the tlut at tmem byte address tlut (TEX_TLUT_BASE + (BP_TX_TLUT & 0x3FF)
//<< 9) for texel x , y
static INLINE u32 tex_tlut_addr(u32 tlut, u32 idx, u32 x, u32 y)
{
	u32 ln = (((tlut - TEX_TLUT_BASE) >> 5) | idx) & (TEX_TLUT_LINES - 1);
	return TEX_TLUT_BASE + ln * 32 + ((x & 1) * 3 + (y & 1) * 12) * 2;
}

//preloads (measured) : a 32 byte line of a type t preload (BP_PRELOAD bits 15-16) holds ram nibble tex_pre_nib(t , s) at
//its nibble s (nibble 0 : the high one of byte 0) ; 4 bit texel formats (I4 , and CI4 / CMPR , not measured) read
//nibble tex_nib4(q) for the q-th nibble of their ram layout , the others nibble q . so 8/16/32 bit formats see ram
//order after type 2/3 preloads , 4 bit ones after type 1
static INLINE u32 tex_pre_nib(u32 t, u32 s)
{
	if (t == 1)//bits 0-3 rotated right
		return (s & 0x30) | (s >> 1 & 7) | (s & 1) << 3;
	if (t == 0)//s bits 0 1 2 3 4 5 -> 0 1 4 2 5 3
		return (s & 3) | (s >> 3 & 1) << 2 | (s >> 5 & 1) << 3 | (s >> 2 & 1) << 4 | (s >> 4 & 1) << 5;
	return s;
}
static INLINE u32 tex_nib4(u32 q)
{
	return (q & 0x30) | (q << 1 & 0xE) | (q >> 3 & 1);
}
//4 bit formats read through tex_nib4 (the decoders read nibbles in ram order , tmem words w[8] of a line -> o[8])
static INLINE bool tex_fmt_4b(u32 fmt)
{
	return fmt == 0x0 || fmt == 0x8 || fmt == 0xE;
}
static INLINE void tex_line_4b(const u32* w, u32* o)
{
	for (u32 i = 0; i < 8; i++)
		o[i] = 0;
	for (u32 q = 0; q < 64; q++)
	{
		u32 s = tex_nib4(q);
		o[q >> 3] |= ((w[s >> 3] >> (28 - (s & 7) * 4)) & 15) << (28 - (q & 7) * 4);
	}
}

//texture formats (BP_TX_IMAGE0 bits 20-23)
#define TF_I4 0x0
#define TF_I8 0x1
#define TF_IA4 0x2
#define TF_IA8 0x3
#define TF_RGB565 0x4
#define TF_RGB5A3 0x5
#define TF_RGBA8 0x6
#define TF_CI4 0x8
#define TF_CI8 0x9
#define TF_CI14X2 0xA
#define TF_CMPR 0xE
//tlut formats (BP_TX_TLUT bits 10-11)
#define TL_IA8 0
#define TL_RGB565 1
#define TL_RGB5A3 2
#define TL_PART 3//not documented : the entry read as I4 / I8 / IA4 , the part by texel x , y (measured)

//block geometry : log2 width/height in texels , 32 byte blocks (rgba8 : 64 , ar then gb)
bool tex_fmt_ok(u32 fmt);
bool tex_fmt_ci(u32 fmt);
u32 tex_blk_wl(u32 fmt);
u32 tex_blk_hl(u32 fmt);
//bytes of a w x h level (whole blocks)
u32 tex_level_bytes(u32 fmt, u32 w, u32 h);

//the levels a map reads (BP_TX_MODE0 min , MODE1 max lod) : up to ceil(max lod) , a preloaded one stops at the 1x1
//level (top) , a ram one at level 10 . levels 11 up read stale cache lines on a wii , here level 10 (our choice)
static INLINE u32 tex_nlev(u32 min, u32 maxlod, u32 w, u32 h, bool tmem)
{
	if (!(min & 3))
		return 1;
	u32 top = 0, ml = (maxlod + 15) >> 4, last;
	for (u32 v = w > h ? w : h; v >>= 1;)
		top++;
	last = tmem ? top : 10;
	return (ml < last ? ml : last) + 1;
}

//level l of a w x h map : lw x lh texels , rows of pitch blocks , ram maps : blk blocks after the base address
//ram maps , I4 .. RGBA8 (measured , docs/hw/GX_PIXEL.md) : bw , bh = w , h in whole blocks , lw = ((w - 1) >> l) + 1 ,
//  pitch = max(bw >> l , 1) (may be less than lw needs , rows overlap) , blk = the sum over k < l of
//  max(lsb(bw) >> k , 1) max(lsb(bh) >> k , 1) (lsb : the lowest set bit) , 0 (the base) when l > top + 1 and l > 3 ,
//  top = log2(4 max(lsb(bw) , lsb(bh))) . power of 2 sizes : the usual chain
//ci , cmpr (not measured , their chains differ on a wii) and preloaded maps : lw = max(w >> l , 1) , whole blocks ,
//  levels one after another , a ram one past top + 1 and 3 at the base , top = log2(max(w , h))
struct tex_lvl
{
	u32 w, h, pitch, blk;
};
static INLINE void tex_lvl_get(u32 fmt, u32 w, u32 h, u32 l, bool tmem, tex_lvl* o)
{
	u32 wl = tex_blk_wl(fmt), hl = tex_blk_hl(fmt), top = 0;
	o->blk = 0;
	if (!tmem && fmt <= 0x6)
	{
		u32 bw = (w + (1 << wl) - 1) >> wl, bh = (h + (1 << hl) - 1) >> hl;
		u32 lw = bw & (0 - bw), lh = bh & (0 - bh);
		o->w = ((w - 1) >> l) + 1;
		o->h = ((h - 1) >> l) + 1;
		o->pitch = bw >> l ? bw >> l : 1;
		for (u32 v = 4 * (lw > lh ? lw : lh); v >>= 1;)
			top++;
		if (l > top + 1 && l > 3)
			return;
		for (u32 k = 0; k < l; k++)
			o->blk += (lw >> k ? lw >> k : 1) * (lh >> k ? lh >> k : 1);
		return;
	}
	o->w = w >> l ? w >> l : 1;
	o->h = h >> l ? h >> l : 1;
	o->pitch = (o->w + (1 << wl) - 1) >> wl;
	for (u32 v = w > h ? w : h; v >>= 1;)
		top++;
	if (l > top + 1 && l > 3)
		return;
	for (u32 k = 0; k < l; k++)
	{
		u32 kw = w >> k ? w >> k : 1, kh = h >> k ? h >> k : 1;
		o->blk += ((kw + (1 << wl) - 1) >> wl) * ((kh + (1 << hl) - 1) >> hl);
	}
}
//the bytes level l reads from its first block on (the last row may be cut by rows overlapping it)
static INLINE u32 tex_lvl_span(u32 fmt, const tex_lvl* v)
{
	u32 wl = tex_blk_wl(fmt), hl = tex_blk_hl(fmt);
	u32 nbx = (v->w + (1 << wl) - 1) >> wl, nby = (v->h + (1 << hl) - 1) >> hl;
	return ((nby - 1) * v->pitch + nbx) * (fmt == 0x6 ? 64 : 32);
}

//efb copies and the texture cache : a wii keeps the cached texels of a texture an efb copy writes over until BP_TEX_INVAL
//(measured w/ 64x64 maps fully sampled , 32 kb cache regions) . here : a cached ram image whose ram bytes fit its map's
//tmem cache regions (BP_TX_IMAGE1 / IMAGE2 bits 15-17 : 3 32 kb , 4 128 kb , 5 512 kb , else none) stays as it was , a
//bigger one is dropped (our choice : on a wii its lines get evicted , the texels mostly the new ones)
static INLINE u32 tex_cache_bytes(u32 i1, u32 i2)
{
	u32 e = (i1 >> 15) & 7, o = (i2 >> 15) & 7;
	return (e >= 3 && e <= 5 ? 0x8000u << (e - 3) * 2 : 0) + (o >= 3 && o <= 5 ? 0x8000u << (o - 3) * 2 : 0);
}

//texture cache budget , the same rule in every renderer's cache (tex.cpp , webgpu/wg_tex.cpp) : an image
//(levels 0 .. nlev - 1 of a w x h map) costs tex_img_cost , a miss w/ more than TEX_BUDGET cached drops
//the whole cache first . the cost is the larger of the decoded (4 bytes a texel) and raw sizes per level ,
//so the raw bytes of the cached images never pass TEX_BUDGET + TEX_COST_MAX
#define TEX_BUDGET (96 << 20)
#define TEX_COST_MAX (6 << 20)//1024 x 1024 , 11 levels
u32 tex_img_cost(u32 fmt, u32 w, u32 h, u32 nlev);

//where the blocks of a level come from
struct tex_src
{
	bool tmem;//false : ram at a ; true : tmem , a = even , b = odd (rgba8 gb blocks)
	u32 a, b;
};

//decodes one w x h level -> out (w*h r g b a bytes , row major) , pitch blocks a row (0 : w in whole blocks) ,
//ci : tlut at tmem byte address tlut
void tex_dec_level(u32 fmt, const tex_src* s, u32 w, u32 h, u32 pitch, u32 tlut_fmt, u32 tlut, u8* out);
