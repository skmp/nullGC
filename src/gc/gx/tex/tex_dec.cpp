//texture decoders : blocks of be words (from ram through g_r32 or from tmem) -> r g b a texels
//texel formats (public gx texture format descriptions , yagcd) :
//  I4 8x8 , 4 bit intensity , left texel in the high nibble     I8 8x4 , 8 bit intensity
//  IA4 8x4 , alpha high nibble , intensity low                  IA8 4x4 , alpha high byte , intensity low
//  RGB565 4x4                                                   RGB5A3 4x4 , bit 15 : rgb555 , else a3 rgb444
//  RGBA8 4x4 , 64 bytes : 16 ar pairs then 16 gb pairs          CI4 8x8 , CI8 8x4 , CI14X2 4x4 (low 14 bits) ,
//  tlut formats IA8 RGB565 RGB5A3 , 3 (not documented , measured) : a part of the entry by texel parity
//  CMPR 8x8 , 4 s3tc like 4x4 sub blocks (tl tr bl br) of 8 bytes : 2 rgb565 colors + 2 bit indices ,
//       row 0 first , the leftmost texel in the top 2 bits of its row byte . the mixes are the ones
//       reported from console tests (not documented) , not s3tc's : color0 > color1 : (5 c0 + 3 c1) >> 3 ,
//       (3 c0 + 5 c1) >> 3 ; else (c0 + c1) / 2 and index 3 the same rgb w/ alpha 0 (8 bit channels)
//intensity formats give i to r g b and a (I4/I8) , n bit fields widen by bit replication
//blocks are row major , a level is padded to whole blocks , rows pitch blocks apart (mip chains , tex_lvl_get)
#include "tex_int.h"
#include "gc/gx/gx_cp.h"
#include "gc/mem/gmem.h"

bool tex_fmt_ok(u32 fmt)
{
	return fmt <= TF_RGBA8 || (fmt >= TF_CI4 && fmt <= TF_CI14X2) || fmt == TF_CMPR;
}

bool tex_fmt_ci(u32 fmt)
{
	return fmt >= TF_CI4 && fmt <= TF_CI14X2;
}

u32 tex_blk_wl(u32 fmt)
{
	switch (fmt)
	{
	case TF_I4:
	case TF_CI4:
	case TF_I8:
	case TF_CI8:
	case TF_IA4:
	case TF_CMPR:
		return 3;
	}
	return 2;
}

u32 tex_blk_hl(u32 fmt)
{
	switch (fmt)
	{
	case TF_I4:
	case TF_CI4:
	case TF_CMPR:
		return 3;
	}
	return 2;
}

u32 tex_level_bytes(u32 fmt, u32 w, u32 h)
{
	u32 wl = tex_blk_wl(fmt), hl = tex_blk_hl(fmt);
	u32 bx = (w + (1 << wl) - 1) >> wl;
	u32 by = (h + (1 << hl) - 1) >> hl;
	return bx * by * (fmt == TF_RGBA8 ? 64 : 32);
}

u32 tex_img_cost(u32 fmt, u32 w, u32 h, u32 nlev)
{
	u32 c = 0;
	for (u32 l = 0; l < nlev; l++)
	{
		tex_lvl v;
		tex_lvl_get(fmt, w, h, l, false, &v);
		u32 d = v.w * v.h * 4, r = tex_level_bytes(fmt, v.w, v.h);
		c += d > r ? d : r;
	}
	return c;
}

//widen n bit fields
static INLINE u32 x4(u32 v)
{
	return v * 17;
}
static INLINE u32 x5(u32 v)
{
	return (v << 3) | (v >> 2);
}
static INLINE u32 x6(u32 v)
{
	return (v << 2) | (v >> 4);
}
static INLINE u32 x3(u32 v)
{
	return (v << 5) | (v << 2) | (v >> 1);
}

static INLINE void put(u8* o, u32 r, u32 g, u32 b, u32 a)
{
	o[0] = (u8)r;
	o[1] = (u8)g;
	o[2] = (u8)b;
	o[3] = (u8)a;
}

static INLINE void c565(u8* o, u32 v)
{
	put(o, x5(v >> 11), x6((v >> 5) & 63), x5(v & 31), 255);
}

static INLINE void c5a3(u8* o, u32 v)
{
	if (v & 0x8000)
		put(o, x5((v >> 10) & 31), x5((v >> 5) & 31), x5(v & 31), 255);
	else
		put(o, x4((v >> 8) & 15), x4((v >> 4) & 15), x4(v & 15), x3((v >> 12) & 7));
}

static INLINE void cia8(u8* o, u32 v)
{
	u32 i = v & 255;
	put(o, i, i, i, v >> 8);
}

//palette entry idx (16 bit , be in tmem , tex_tlut_addr) of texel x , y of a ci format
static INLINE void ctlut(u8* o, u32 fmt, u32 cf, u32 tlut, u32 idx, u32 x, u32 y)
{
	u32 a = tex_tlut_addr(tlut, idx, x, y);
	u32 w = tex_tmem[a >> 2];
	u32 v = (a & 2) ? w & 0xFFFF : w >> 16;
	if (fmt == TL_RGB565)
		c565(o, v);
	else if (fmt == TL_RGB5A3)
		c5a3(o, v);
	else if (fmt == TL_IA8)
		cia8(o, v);
	else if (cf == TF_CI4)
	{
		//TL_PART : ci4 the nibble (x & 1) * 2 + (y & 1) from the top as I4 , ci8 the byte x & 1 (high first) as I8 ,
		//ci14x2 that byte as IA4
		u32 i = x4((v >> (12 - ((x & 1) * 2 + (y & 1)) * 4)) & 15);
		put(o, i, i, i, i);
	}
	else
	{
		u32 b = (v >> (8 - (x & 1) * 8)) & 255;
		if (cf == TF_CI8)
			put(o, b, b, b, b);
		else
			put(o, x4(b & 15), x4(b & 15), x4(b & 15), x4(b >> 4));
	}
}

//4 bit , 8 bit , 16 bit texel n of a block (row major in the block) out of the be words
static INLINE u32 nib(const u32* w, u32 n)
{
	return (w[n >> 3] >> (28 - (n & 7) * 4)) & 15;
}
static INLINE u32 byt(const u32* w, u32 n)
{
	return (w[n >> 2] >> (24 - (n & 3) * 8)) & 255;
}
static INLINE u32 hw16(const u32* w, u32 n)
{
	return (w[n >> 1] >> (16 - (n & 1) * 16)) & 0xFFFF;
}

//cmpr sub block (2 words) -> 4x4 texels at o (row stride in texels) , clipped to cw x ch
static void dec_s3(const u32* w, u8* o, u32 stride, u32 cw, u32 ch)
{
	u32 c0 = w[0] >> 16, c1 = w[0] & 0xFFFF;
	u8 p[4][4];
	c565(p[0], c0);
	c565(p[1], c1);
	for (u32 c = 0; c < 3; c++)
	{
		u32 a = p[0][c], b = p[1][c];
		if (c0 > c1)
		{
			p[2][c] = (u8)((5 * a + 3 * b) >> 3);
			p[3][c] = (u8)((3 * a + 5 * b) >> 3);
		}
		else
		{
			p[2][c] = (u8)((a + b) / 2);
			p[3][c] = p[2][c];
		}
	}
	p[2][3] = 255;
	p[3][3] = c0 > c1 ? 255 : 0;
	for (u32 y = 0; y < ch; y++)
		for (u32 x = 0; x < cw; x++)
			memcpy(o + (y * stride + x) * 4, p[(w[1] >> (30 - y * 8 - x * 2)) & 3], 4);
}

//one block (words w) -> texels at o , clipped to cw x ch
static void dec_blk(u32 fmt, const u32* w, u32 tf, u32 tlut, u8* o, u32 stride, u32 cw, u32 ch)
{
	if (fmt == TF_CMPR)
	{
		for (u32 k = 0; k < 4; k++)
		{
			u32 sx = (k & 1) * 4, sy = (k >> 1) * 4;
			if (sx < cw && sy < ch)
				dec_s3(w + k * 2, o + (sy * stride + sx) * 4, stride, cw - sx < 4 ? cw - sx : 4, ch - sy < 4 ? ch - sy : 4);
		}
		return;
	}
	u32 bw = 1 << tex_blk_wl(fmt);
	for (u32 y = 0; y < ch; y++)
	{
		for (u32 x = 0; x < cw; x++)
		{
			u32 n = y * bw + x;
			u8* t = o + (y * stride + x) * 4;
			u32 v;
			switch (fmt)
			{
			case TF_I4:
				v = x4(nib(w, n));
				put(t, v, v, v, v);
				break;
			case TF_I8:
				v = byt(w, n);
				put(t, v, v, v, v);
				break;
			case TF_IA4:
				v = byt(w, n);
				put(t, x4(v & 15), x4(v & 15), x4(v & 15), x4(v >> 4));
				break;
			case TF_IA8:
				cia8(t, hw16(w, n));
				break;
			case TF_RGB565:
				c565(t, hw16(w, n));
				break;
			case TF_RGB5A3:
				c5a3(t, hw16(w, n));
				break;
			case TF_RGBA8: {
				u32 ar = hw16(w, n), gb = hw16(w + 8, n);
				put(t, ar & 255, gb >> 8, gb & 255, ar >> 8);
				break;
			}
			case TF_CI4:
				ctlut(t, tf, fmt, tlut, nib(w, n), x, y);
				break;
			case TF_CI8:
				ctlut(t, tf, fmt, tlut, byt(w, n), x, y);
				break;
			case TF_CI14X2:
				ctlut(t, tf, fmt, tlut, hw16(w, n) & 0x3FFF, x, y);
				break;
			default:
				put(t, 0, 0, 0, 0);
				break;
			}
		}
	}
}

void tex_dec_level(u32 fmt, const tex_src* s, u32 w, u32 h, u32 pitch, u32 tlut_fmt, u32 tlut, u8* out)
{
	if (!tex_fmt_ok(fmt))
	{
		memset(out, 0, w * h * 4);
		return;
	}
	u32 wl = tex_blk_wl(fmt), hl = tex_blk_hl(fmt);
	u32 bw = 1 << wl, bh = 1 << hl;
	u32 nbx = (w + bw - 1) >> wl, nby = (h + bh - 1) >> hl;
	u32 bsz = fmt == TF_RGBA8 ? 64 : 32;
	u32 pa = s->a & GX_PA_MASK;
	pitch = pitch ? pitch : nbx;
	if (!s->tmem && !gx_ram_ok(pa, ((nby - 1) * pitch + nbx) * bsz))
	{
		memset(out, 0, w * h * 4);
		return;
	}
	u32 wd[16];
	for (u32 by = 0; by < nby; by++)
	{
		for (u32 bx = 0; bx < nbx; bx++)
		{
			u32 k = by * pitch + bx;
			if (!s->tmem)
			{
				for (u32 i = 0; i < bsz / 4; i++)
					wd[i] = g_r32(pa + k * bsz + i * 4);
			}
			else if (fmt == TF_RGBA8)
			{
				//preloaded rgba8 : ar blocks in the even half , gb blocks at the same index in the odd
				u32 e = ((s->a + k * 32) & TEX_TMEM_MASK) >> 2;
				u32 o = ((s->b + k * 32) & TEX_TMEM_MASK) >> 2;
				for (u32 i = 0; i < 8; i++)
				{
					wd[i] = tex_tmem[e + i];
					wd[8 + i] = tex_tmem[o + i];
				}
			}
			else
			{
				u32 e = ((s->a + k * 32) & TEX_TMEM_MASK) >> 2;
				for (u32 i = 0; i < 8; i++)
					wd[8 + i] = tex_tmem[e + i];
				if (tex_fmt_4b(fmt))
					tex_line_4b(wd + 8, wd);
				else
					memcpy(wd, wd + 8, 32);
			}
			u32 x0 = bx << wl, y0 = by << hl;
			u32 cw = w - x0 < bw ? w - x0 : bw;
			u32 ch = h - y0 < bh ? h - y0 : bh;
			dec_blk(fmt, wd, tlut_fmt, tlut, out + (y0 * w + x0) * 4, w, cw, ch);
		}
	}
}
