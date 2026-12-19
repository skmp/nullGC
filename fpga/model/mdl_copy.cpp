//copy unit : BP_COPY on the efb as left by every earlier command (COMMANDS.md 7.3) : source pixels from the sdram
//tiles w/ pending clears applied , the vertical filter (an odd h's stale lines) , gamma , y u v , the source grid
//through the ring (2 tiles of 16x16 pixels kept across copies , what the grid outside the rect reads) , xfb (yuyv , y
//scale , field mode) or texture blocks (box filter , all copy formats , 16 pixel strips) into guest ram , the texture
//cache drops the ram lines each block row wrote ; then the clear (odd h , odd y shapes) ,
//lazily : whole tiles become pending state , partial tiles are written in sdram (COMMANDS.md 9.2)
//bit exact w/ sw_copy.cpp (copy_xfb , copy_tex , copy_clear , sw_rgb_yuv , the gamma tables)
#include "mdl.h"

//round (255 * (i / 255) ^ (1 / g)) , g 1.7 and 2.2 (the tables of sw_copy.cpp)
static const u8 gamma17[256] = {
	0, 10, 15, 19, 22, 25, 28, 31, 33, 36, 38, 40, 42, 44, 46, 48,
	50, 52, 54, 55, 57, 59, 60, 62, 64, 65, 67, 68, 70, 71, 72, 74,
	75, 77, 78, 79, 81, 82, 83, 84, 86, 87, 88, 89, 91, 92, 93, 94,
	95, 97, 98, 99, 100, 101, 102, 103, 105, 106, 107, 108, 109, 110, 111, 112,
	113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128,
	129, 130, 131, 132, 133, 134, 135, 135, 136, 137, 138, 139, 140, 141, 142, 143,
	144, 144, 145, 146, 147, 148, 149, 150, 150, 151, 152, 153, 154, 155, 156, 156,
	157, 158, 159, 160, 160, 161, 162, 163, 164, 164, 165, 166, 167, 168, 168, 169,
	170, 171, 172, 172, 173, 174, 175, 175, 176, 177, 178, 178, 179, 180, 181, 181,
	182, 183, 184, 184, 185, 186, 187, 187, 188, 189, 190, 190, 191, 192, 192, 193,
	194, 195, 195, 196, 197, 197, 198, 199, 199, 200, 201, 202, 202, 203, 204, 204,
	205, 206, 206, 207, 208, 208, 209, 210, 210, 211, 212, 212, 213, 214, 214, 215,
	216, 216, 217, 218, 218, 219, 220, 220, 221, 222, 222, 223, 224, 224, 225, 226,
	226, 227, 227, 228, 229, 229, 230, 231, 231, 232, 233, 233, 234, 234, 235, 236,
	236, 237, 238, 238, 239, 239, 240, 241, 241, 242, 242, 243, 244, 244, 245, 245,
	246, 247, 247, 248, 248, 249, 250, 250, 251, 251, 252, 253, 253, 254, 254, 255
};
static const u8 gamma22[256] = {
	0, 21, 28, 34, 39, 43, 46, 50, 53, 56, 59, 61, 64, 66, 68, 70,
	72, 74, 76, 78, 80, 82, 84, 85, 87, 89, 90, 92, 93, 95, 96, 98,
	99, 101, 102, 103, 105, 106, 107, 109, 110, 111, 112, 114, 115, 116, 117, 118,
	119, 120, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135,
	136, 137, 138, 139, 140, 141, 142, 143, 144, 144, 145, 146, 147, 148, 149, 150,
	151, 151, 152, 153, 154, 155, 156, 156, 157, 158, 159, 160, 160, 161, 162, 163,
	164, 164, 165, 166, 167, 167, 168, 169, 170, 170, 171, 172, 173, 173, 174, 175,
	175, 176, 177, 178, 178, 179, 180, 180, 181, 182, 182, 183, 184, 184, 185, 186,
	186, 187, 188, 188, 189, 190, 190, 191, 192, 192, 193, 194, 194, 195, 195, 196,
	197, 197, 198, 199, 199, 200, 200, 201, 202, 202, 203, 203, 204, 205, 205, 206,
	206, 207, 207, 208, 209, 209, 210, 210, 211, 212, 212, 213, 213, 214, 214, 215,
	215, 216, 217, 217, 218, 218, 219, 219, 220, 220, 221, 221, 222, 223, 223, 224,
	224, 225, 225, 226, 226, 227, 227, 228, 228, 229, 229, 230, 230, 231, 231, 232,
	232, 233, 233, 234, 234, 235, 235, 236, 236, 237, 237, 238, 238, 239, 239, 240,
	240, 241, 241, 242, 242, 243, 243, 244, 244, 245, 245, 246, 246, 247, 247, 248,
	248, 249, 249, 249, 250, 250, 251, 251, 252, 252, 253, 253, 254, 254, 255, 255
};

struct cpy
{
	mdl* m;
	u32 fmt;
	bool z;
	s32 x0, y0, x1, y1;//source rect , inclusive , x0 even (x & ~1)
	bool odd;//the rect's x is odd
	u32 wp, wc, wn;//filter weights
	bool ct, cb;
	const u8* gt;//gamma table , 0 : none
	u64 rd;//source pixels read
	//odd h w/ a vertical filter , the stale line buffer : on , ts the last 16 line tile's first row , n = (t + 1) / 2 ,
	//the top clamp w/ ts 0 , the last row's columns below from line sl at x + 4 (n even) , the width (tex w , xfb pw)
	bool st, t0, sn, xfb;
	s32 ts, n, sl, sw;
};

static void rgb_yuv(const u8 c[4], u8 yuv[3])
{
	//16 bit sums
	s32 r = c[0], g = c[1], b = c[2];
	yuv[0] = (u8)(cutu((u32)(66 * r + 129 * g + 25 * b + 4224), 16) >> 8);
	yuv[1] = (u8)(cutu((u32)(112 * b - 38 * r - 74 * g + 32896), 16) >> 8);
	yuv[2] = (u8)(cutu((u32)(112 * r - 94 * g - 18 * b + 32896), 16) >> 8);
}

static INLINE u32 src_z(cpy* c, s32 x, s32 y)
{
	c->rd++;
	return mdl_efb_rd(c->m, (u32)mdl_clampi(x, 0, MDL_EFB_W - 1), (u32)mdl_clampi(y, 0, MDL_EFB_H - 1), true);
}

static void src_c(cpy* c, s32 x, s32 y, u8 o[4])
{
	c->rd++;
	mdl_efb_dec(c->fmt, mdl_efb_rd(c->m, (u32)mdl_clampi(x, 0, MDL_EFB_W - 1), (u32)mdl_clampi(y, 0, MDL_EFB_H - 1), false), o);
}

//one source pixel through the vertical filter (z : z as colour)
static void filt(cpy* c, s32 x, s32 y, u8 o[4])
{
	if (c->z)
	{
		u32 z = src_z(c, x, y);
		o[0] = (u8)(z >> 16);
		o[1] = (u8)(z >> 8);
		o[2] = (u8)z;
		o[3] = 255;
		return;
	}
	s32 yp = y - 1, yn = y + 1, xn = x, j = x - c->x0;
	if (c->ct && yp < c->y0)
		yp = c->y0;
	if (c->cb && yn > c->y1)
		yn = c->y1;
	//the line buffer of an odd h : the last tile's first row above from y - 2 w/ the bottom clamp ; its last row below
	//from itself w/ the top clamp and ts 0 , else n even : columns j & 15 in 0 1 4 5 8 9 (the pair + 5 in the width)
	//from line sl at x + 4 , but pair 0 of n 8 texture copies only for ts 0 , or ts 16 in strip 0
	if (c->st && y == c->y0 + c->ts && c->cb && !c->t0)
		yp = y - 2;
	if (c->st && y == c->y1 && c->t0)
		yn = y;
	bool p0 = c->n != 8 || (j & 15) >= 2 || c->xfb || c->ts == 0 || (c->ts == 16 && j < 16);
	if (c->sn && y == c->y1 && (j & 15) < 10 && !(j & 2) && (j & ~1) + 5 < c->sw && p0)
		yn = c->sl, xn = x + 4;
	u8 p[4], n[4];
	src_c(c, x, yp, p);
	src_c(c, x, y, o);
	src_c(c, xn, yn, n);
	for (u32 i = 0; i < 3; i++)
	{
		//coefficients 7 8 7 bits , the sum keeps 15 (the measured & 511)
		u32 v = cutu((u32)(mul(MU_CP, p[i], -8, c->wp, -7) + mul(MU_CP, o[i], -8, c->wc, -8) + mul(MU_CP, n[i], -8, c->wn, -7)), 15) >> 6;
		o[i] = (u8)(v > 255 ? 255 : v);
	}
}

static INLINE void gamma(const cpy* c, u8 o[4])
{
	if (c->gt)
		for (u32 j = 0; j < 3; j++)
			o[j] = c->gt[o[j]];
}

//the source grid (whole output blocks , x 2 w/ the box filter ; xfb : w rounded up to 16 , h lines) , r g b a / y u v a
#define CP_GW 1024
static u8 grid[CP_GW * CP_GW][4];
static u32 gw, gh;

//the ring walk : 16 wide strips left to right , each top to bottom , tile n w/ ring tile n & 1 . a grid pixel in the rect
//(w/o column min(w , 16) - 1 when x is odd) goes into the ring , any other takes the ring's . 512 x 32 bit , 9 bit index
static void ring_walk(mdl* m, u32 w, u32 h, bool oddx)
{
	u32 nty = (gh + 15) >> 4, ox = oddx ? (w < 16 ? w - 1 : 15) : ~0u;
	for (u32 g = 0; g * 16 < gw; g++)
		for (u32 ty = 0; ty < nty; ty++)
		{
			u8(*r)[16][4] = m->cring[(g * nty + ty) & 1];
			for (u32 y = ty * 16; y < ty * 16 + 16 && y < gh; y++)
				for (u32 x = g * 16; x < g * 16 + 16 && x < gw; x++)
				{
					u8 *p = grid[y * gw + x], *q = r[y & 15][x & 15];
					if (x < w && y < h && x != ox)
						memcpy(q, p, 4);
					else
						memcpy(p, q, 4);
				}
		}
	m->cov[C_CP_RING] += w < gw || h < gh || oddx;
}

//grid line y of an xfb copy : even pixels y u' v' a , odd y 0 0 a . u' v' : (left + 2 even + odd) >> 2 , left the
//pixel before the pair (the even one for the first)
static void xfb_row(cpy* c, u32 y, u32 pw)
{
	u8 l[3] = {};
	for (u32 x = 0; x < pw; x += 2)
	{
		u8 px[2][4], yuv[2][3];
		for (u32 k = 0; k < 2; k++)
		{
			filt(c, c->x0 + (s32)(x + k), c->y0 + (s32)y, px[k]);
			gamma(c, px[k]);
			rgb_yuv(px[k], yuv[k]);
		}
		if (!x)
			memcpy(l, yuv[0], 3);
		u8 *e = grid[y * gw + x], *o = e + 4;
		e[0] = yuv[0][0];
		e[1] = (u8)((l[1] + 2 * yuv[0][1] + yuv[1][1]) >> 2);
		e[2] = (u8)((l[2] + 2 * yuv[0][2] + yuv[1][2]) >> 2);
		e[3] = px[0][3];
		o[0] = yuv[1][0];
		o[1] = o[2] = 0;
		o[3] = px[1][3];
		memcpy(l, yuv[1], 3);
	}
}

static u32 copy_xfb(cpy* c, const gx_snap* st, u32 ctrl)
{
	const u32* bp = st->bp;
	mdl* m = c->m;
	u32 dst = (bp[BP_COPY_DST] << 5) & MDL_PA_MASK, stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = (u32)(c->x1 - c->x0 + 1), h = (u32)(c->y1 - c->y0 + 1), s = 256, wr = 0;
	if ((ctrl >> 10) & 1)
	{
		s = bp[BP_COPY_YSCALE] & 0x1FF;
		if (!s)
			s = 256;
	}
	u32 pw = (w + 1) & ~1u, fm = (ctrl >> 12) & 3;
	gw = (w + 15) & ~15u;
	gh = h;
	c->sw = (s32)pw;
	for (u32 y = 0; y < h; y++)
		xfb_row(c, y, pw);
	ring_walk(m, w, h, c->odd);
	m->cov[C_CP_FIELD] += fm != 0;
	if (fm == 1)
		return 0;
	//the line position n s , 19 bits : the stop test reads the next one , up to 2^18 and more for 1024 lines . field
	//mode 2 / 3 : the even / odd ones
	u32 la = dst;
	for (u32 pos = 0, i = 0; pos <= (h - 1) << 8; pos = cutu(pos + s, 19), i++)
	{
		if (fm && (i & 1) != fm - 2)
			continue;
		//2 lines of the grid , lerped
		u32 t = pos & 255, l0 = pos >> 8, l1 = l0 + 1 < h ? l0 + 1 : l0;
		if (!mdl_ram_ok(m, la, gw * 2))
			break;
		const u8(*a)[4] = &grid[l0 * gw], (*b)[4] = &grid[l1 * gw];
		for (u32 x = 0; x < gw; x += 2)
		{
			u8 pa[4] = { a[x][0], a[x][1], a[x + 1][0], a[x][2] }, pb[4] = { b[x][0], b[x][1], b[x + 1][0], b[x][2] };
			for (u32 k = 0; k < 4; k++)
				m->ram[la + x * 2 + k] = (u8)(pa[k] + (u32)((mul(MU_CP, pb[k] - pa[k], 9, t, -8) + 128) >> 8));
		}
		wr += gw * 2;
		la += stride;
	}
	return wr;
}

//a color pixel as it's stored : gamma , y u v (i formats)
static void tex_c(const cpy* c, bool inten, u8 o[4])
{
	gamma(c, o);
	if (inten)
		rgb_yuv(o, o);
}

//output pixel (ox , oy) from the grid : the box filter (z : of the 24 bit z , rounded)
static void tex_px(const cpy* c, bool half, u32 ox, u32 oy, u8 o[4])
{
	if (!half)
	{
		memcpy(o, grid[oy * gw + ox], 4);
		return;
	}
	const u8* p[4] = { grid[oy * 2 * gw + ox * 2], grid[oy * 2 * gw + ox * 2 + 1], grid[(oy * 2 + 1) * gw + ox * 2],
	                   grid[(oy * 2 + 1) * gw + ox * 2 + 1] };
	if (c->z)
	{
		u32 z = 2;
		for (u32 i = 0; i < 4; i++)
			z += (u32)p[i][0] << 16 | (u32)p[i][1] << 8 | p[i][2];
		z >>= 2;
		o[0] = (u8)(z >> 16);
		o[1] = (u8)(z >> 8);
		o[2] = (u8)z;
		o[3] = 255;
		return;
	}
	for (u32 i = 0; i < 4; i++)
		o[i] = (u8)((p[0][i] + p[1][i] + p[2][i] + p[3][i]) >> 2);
}

static u32 copy_tex(cpy* c, const gx_snap* st, u32 ctrl)
{
	const u32* bp = st->bp;
	mdl* m = c->m;
	u32 tf = (ctrl >> 4) & 7;
	bool inten = !c->z && tf <= 3 && !((ctrl >> 3) & 1);
	if (c->z)
		tf |= ctrl & 8;
	bool half = (ctrl >> 9) & 1;
	if (c->z && tf == 3)
		tf = 11;
	u32 bw, bh, bpp;
	switch (tf)
	{
	case 0:
		bw = 8, bh = 8, bpp = 4;
		break;
	case 1:
	case 2:
	case 7:
	case 8:
	case 9:
	case 10:
		bw = 8, bh = 4, bpp = 8;
		break;
	case 3:
	case 4:
	case 5:
	case 11:
	case 12:
		bw = 4, bh = 4, bpp = 16;
		break;
	case 6:
		bw = 4, bh = 4, bpp = 32;
		break;
	default:
		return 0;//not a copy format : nothing written
	}
	u32 dst = (bp[BP_COPY_DST] << 5) & MDL_PA_MASK, stride = (bp[BP_COPY_STRIDE] & 0x3FF) << 5;
	u32 w = (u32)(c->x1 - c->x0 + 1), h = (u32)(c->y1 - c->y0 + 1);
	u32 ow = half ? (w + 1) >> 1 : w, oh = half ? (h + 1) >> 1 : h;
	u32 nbx = (ow + bw - 1) / bw, nby = (oh + bh - 1) / bh, bsz = bpp == 32 ? 64 : 32, wr = 0;
	gw = nbx * bw << half;
	gh = nby * bh << half;
	w = w < gw ? w : gw;
	h = h < gh ? h : gh;
	c->sw = (s32)w;
	for (u32 y = 0; y < h; y++)
		for (u32 x = 0; x < w; x++)
		{
			u8* o = grid[y * gw + x];
			filt(c, c->x0 + (s32)x, c->y0 + (s32)y, o);
			if (!c->z)
				tex_c(c, inten, o);
		}
	ring_walk(m, w, h, c->odd);
	//the rows in ram , written in 16 pixel wide strips , each top to bottom (a narrower stride : the last write stays)
	u32 nr = 0, ns = bw < 16 ? 16 / bw : 1;
	while (nr < nby && mdl_ram_ok(m, dst + nr * stride, nbx * bsz))
		nr++;
	for (u32 sx = 0; sx < nbx; sx += ns)
		for (u32 by = 0; by < nr; by++)
		{
			u32 row = dst + by * stride;
			for (u32 bx = sx; bx < sx + ns && bx < nbx; bx++)
			{
				u8 blk[64];
				memset(blk, 0, sizeof(blk));
				for (u32 py = 0; py < bh; py++)
					for (u32 px = 0; px < bw; px++)
					{
						u8 o[4];
						tex_px(c, half, bx * bw + px, by * bh + py, o);
						u32 x = o[0];
						u32 i = py * bw + px, v;
						switch (tf)
						{
						case 0:
							blk[i >> 1] |= (u8)((x >> 4) << ((i & 1) ? 0 : 4));
							break;
						case 1:
							blk[i] = (u8)x;
							break;
						case 2:
							blk[i] = (u8)((o[3] & 0xF0) | x >> 4);
							break;
						case 7:
							blk[i] = o[3];
							break;
						case 8:
							blk[i] = o[0];
							break;
						case 9:
							blk[i] = o[1];
							break;
						case 10:
							blk[i] = o[2];
							break;
						case 6:
							blk[i * 2] = o[3];
							blk[i * 2 + 1] = o[0];
							blk[32 + i * 2] = o[1];
							blk[32 + i * 2 + 1] = o[2];
							break;
						default:
							if (tf == 3)
								v = (u32)o[3] << 8 | x;
							else if (tf == 4)
								v = (u32)(o[0] >> 3) << 11 | (u32)(o[1] >> 2) << 5 | (u32)(o[2] >> 3);
							else if (tf == 5)
								v = o[3] >= 0xE0 ? 0x8000 | (u32)(o[0] >> 3) << 10 | (u32)(o[1] >> 3) << 5 | (u32)(o[2] >> 3)
								                 : (u32)(o[3] >> 5) << 12 | (u32)(o[0] >> 4) << 8 | (u32)(o[1] >> 4) << 4 | (u32)(o[2] >> 4);
							else if (tf == 11)
								v = (u32)o[0] << 8 | o[1];
							else
								v = (u32)o[1] << 8 | o[2];
							blk[i * 2] = (u8)(v >> 8);
							blk[i * 2 + 1] = (u8)v;
							break;
						}
					}
				memcpy(&m->ram[row + bx * bsz], blk, bsz);
			}
		}
	for (u32 by = 0; by < nr; by++)
	{
		wr += nbx * bsz;
		mdl_tc_drop(m, 3, dst + by * stride, dst + by * stride + nbx * bsz);
	}
	return wr;
}

//the clear : whole tiles merge into the pending state , partial tiles are written in sdram
static void copy_clear(cpy* c, const gx_snap* st)
{
	const u32* bp = st->bp;
	mdl* m = c->m;
	u8 cc[4] = { (u8)bp[BP_CLEAR_AR], (u8)(bp[BP_CLEAR_GB] >> 8), (u8)bp[BP_CLEAR_GB], (u8)(bp[BP_CLEAR_AR] >> 8) };
	u32 fmt = bp[BP_PE_CTRL] & 7;
	u32 cv = mdl_efb_enc(fmt, cc), wm = gv_wmask(bp[BP_PE_CTRL], bp[BP_BLEND]);
	bool zw = (bp[BP_ZMODE] >> 4) & 1;
	u32 zv = bp[BP_CLEAR_Z] & (fmt == 2 ? 0xFFFF00 : 0xFFFFFF);
	//from x & ~1 , a multiple of 4 wide . odd h : rows in 16 row tiles , the last tile's last 1 or 2 (bottom clamp) quad
	//rows (the last row below the rect) every other pixel pair . odd y , even h : not the first and last row , h <= 16
	//the last 2 rows from h - 1 (h - 3 w/ the bottom clamp) every other pair . rows [y0 , y1] , whole [yb , yf)
	s32 h = c->y1 - c->y0 + 1, x0 = c->x0 & ~1, x1 = mdl_clampi(x0 + ((c->x1 - c->x0) | 3), 0, MDL_EFB_W - 1);
	s32 y0 = c->y0, y1 = c->y1 + (h & 1), yb = y0, yf = y0 + h, par = 0;
	if (h & 1)
	{
		s32 lt = (h - 1) & ~15, n = (h - lt + 1) >> 1, k = c->cb ? 2 : 1;
		yf = y0 + lt + 2 * (n > k ? n - k : 0);
		par = (n + k - 1) & 1;
	}
	else if (y0 & 1)
	{
		s32 n = h >> 1;
		yb = y0 + 1;
		yf = y0 + h - (h <= 16 && c->cb ? 3 : 1);
		y1 = h > 16 ? yf - 1 : yf + 1;
		y0 = yf < yb ? yf : yb;
		par = (n + c->cb) & 1;
	}
	y1 = mdl_clampi(y1, 0, MDL_EFB_H - 1);
	if (x0 >= MDL_EFB_W || y0 >= MDL_EFB_H)
		return;
	for (s32 ty = y0 >> 5; ty <= y1 >> 5; ty++)
		for (s32 tx = x0 >> 5; tx <= x1 >> 5; tx++)
		{
			u32 t = (u32)(ty * MDL_TX + tx);
			s32 bx0 = tx * 32, by0 = ty * 32, by1 = by0 + 31 < MDL_EFB_H - 1 ? by0 + 31 : MDL_EFB_H - 1;
			mdl_tst* s = &m->ts[t];
			if (x0 <= bx0 && x1 >= bx0 + 31 && yb <= by0 && yf > by1)
			{
				if (wm)
				{
					if (!s->cpend)
						s->cmask = s->cval = 0;
					s->cval = (s->cval & ~wm) | (cv & wm);
					s->cmask |= wm;
					s->cpend = true;
				}
				if (zw)
				{
					s->zpend = true;
					s->zval = zv;
				}
				m->cov[C_CL_FULL]++;
				m->cov[C_CL_Z] += zw;
				continue;
			}
			mdl_tile_flush(m, t);
			m->cov[C_CL_PART]++;
			m->cov[C_CL_Z] += zw;
			s32 ix0 = x0 > bx0 ? x0 : bx0, ix1 = x1 < bx0 + 31 ? x1 : bx0 + 31;
			s32 iy0 = y0 > by0 ? y0 : by0, iy1 = y1 < by1 ? y1 : by1;
			u32 n = 0;
			for (s32 y = iy0; y <= iy1; y++)
				for (s32 x = ix0; x <= ix1; x++)
				{
					if ((y < yb || y >= yf) && ((x - x0) >> 1 & 1) != par)
						continue;
					n++;
					u32 i = (u32)((y & 31) * 32 + (x & 31));
					m->sd_c[t][i] = (m->sd_c[t][i] & ~wm) | (cv & wm);
					if (zw)
						m->sd_z[t][i] = zv;
				}
			m->perf[P_SD_RD] += wm != 0xFFFFFF ? n * 4 : 0;
			m->perf[P_SD_WR] += n * 4 * (zw ? 2 : 1);
		}
}

void mdl_copy(mdl* m, const gx_snap* st)
{
	const u32* bp = st->bp;
	u32 ctrl = bp[BP_COPY];
	cpy c;
	c.m = m;
	c.fmt = bp[BP_PE_CTRL] & 7;
	c.z = c.fmt == 3;
	c.x0 = (s32)(bp[BP_COPY_SRC] & 0x3FF);
	c.y0 = (s32)((bp[BP_COPY_SRC] >> 10) & 0x3FF);
	c.x1 = c.x0 + (s32)(bp[BP_COPY_SIZE] & 0x3FF);
	c.y1 = c.y0 + (s32)((bp[BP_COPY_SIZE] >> 10) & 0x3FF);
	u32 f0 = bp[BP_COPY_FILTER0], f1 = bp[BP_COPY_FILTER1];
	c.wp = (f0 & 63) + ((f0 >> 6) & 63);
	c.wc = ((f0 >> 12) & 63) + ((f0 >> 18) & 63) + (f1 & 63);
	c.wn = ((f1 >> 6) & 63) + ((f1 >> 12) & 63);
	c.ct = ctrl & 1;
	c.cb = (ctrl >> 1) & 1;
	u32 g = (ctrl >> 7) & 3;
	c.gt = g == 0 ? 0 : g == 1 ? gamma17
	                           : gamma22;
	c.rd = 0;
	s32 ch = c.y1 - c.y0 + 1;
	c.xfb = (ctrl >> 14) & 1;
	c.st = !c.z && (ch & 1) && (c.wp || c.wn);
	c.ts = (ch - 1) & ~15;
	c.n = (ch - c.ts + 1) >> 1;
	c.t0 = c.ct && c.ts == 0;
	c.sn = c.st && !c.t0 && !(c.n & 1);
	c.sl = c.y0 + c.ts - (c.cb ? 2 : 1);
	c.sw = 0;
	u64* cv = m->cov;
	bool xfb = (ctrl >> 14) & 1;
	cv[C_CP_XFB] += xfb;
	cv[C_CP_GAMMA] += c.gt && !c.z;
	cv[C_CP_YSCALE] += xfb && ((ctrl >> 10) & 1);
	cv[C_CP_ZSRC] += c.z;
	cv[C_CP_BOX] += !xfb && ((ctrl >> 9) & 1);
	cv[C_CP_FILT] += !c.z && (c.wp || c.wn || c.wc != 64);
	cv[C_CP_INTEN] += !xfb && !c.z && !(ctrl & 0x48);
	cv[C_CP_CLAMP] += (ctrl & 3) != 0;
	if (!xfb)
		cv[C_CP_TF + (((ctrl >> 4) & 7) | (c.z ? ctrl & 8 : 0))]++;
	//odd x : read from x & ~1 , the clear keeps the rect
	c.odd = c.x0 & 1;
	c.x0 &= ~1;
	c.x1 -= c.odd;
	u32 wr = xfb ? copy_xfb(&c, st, ctrl) : copy_tex(&c, st, ctrl);
	c.x0 += c.odd;
	c.x1 += c.odd;
	if ((ctrl >> 11) & 1)
		copy_clear(&c, st);
	m->perf[P_COPIES]++;
	m->perf[P_DDR_WR] += wr;
	//timing : the source rows stream out of sdram once (a 3 row window holds the filter rows) , the lines go to ddr3
	u64 sb = (u64)(c.y1 - c.y0 + 3) * (u64)(c.x1 - c.x0 + 1) * 4;
	if (!c.rd)
		sb = 0;
	m->perf[P_SD_RD] += sb;
	double ts = sb / m->c.sdram_bpc, td = wr / 8.0, t = ts > td ? ts : td;
	double t0 = m->now > m->sd_t ? m->now : m->sd_t;
	m->now = t0 + t + 16;
	m->sd_t = m->now;
	m->perf[P_BUSY] += (u64)(t + 16);
}
