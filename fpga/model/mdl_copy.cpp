//copy unit : BP_COPY on the efb as left by every earlier command (COMMANDS.md 7.3) : source pixels from the sdram
//tiles w/ pending clears applied , the vertical filter , gamma , xfb (yuyv , y scale) or texture blocks (y , box filter ,
//all copy formats) into guest ram , the texture cache drops the ram lines each block row wrote ; then the clear ,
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
	s32 x0, y0, x1, y1;//source rect , inclusive
	u32 wp, wc, wn;//filter weights
	bool ct, cb;
	const u8* gt;//gamma table , 0 : none
	u64 rd;//source pixels read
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
	s32 yp = y - 1, yn = y + 1;
	if (c->ct && yp < c->y0)
		yp = c->y0;
	if (c->cb && yn > c->y1)
		yn = c->y1;
	u8 p[4], n[4];
	src_c(c, x, yp, p);
	src_c(c, x, y, o);
	src_c(c, x, yn, n);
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

//xfb bytes of the pixel pair at column x , efb line y : y0 , u , y1 , v . u v : (left + 2 even + odd) >> 2
static void xfb_pair(cpy* c, u32 x, s32 y, u8 o[4])
{
	u8 yuv[3][3];
	for (u32 k = 0; k < 3; k++)
	{
		u8 px[4];
		u32 cx = x + k;
		filt(c, c->x0 + (s32)(cx ? cx - 1 : 0), y, px);
		gamma(c, px);
		rgb_yuv(px, yuv[k]);
	}
	o[0] = yuv[1][0];
	o[1] = (u8)((yuv[0][1] + 2 * yuv[1][1] + yuv[2][1]) >> 2);
	o[2] = yuv[2][0];
	o[3] = (u8)((yuv[0][2] + 2 * yuv[1][2] + yuv[2][2]) >> 2);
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
	u32 pw = (w + 1) & ~1u;
	//the line position n s , 19 bits : the stop test reads the next one , up to 2^18 and more for 1024 lines
	for (u32 pos = 0, la = dst; pos <= (h - 1) << 8; pos = cutu(pos + s, 19), la += stride)
	{
		//2 lines of the source , lerped
		u32 t = pos & 255, l0 = pos >> 8, l1 = l0 + 1 < h ? l0 + 1 : l0;
		if (!mdl_ram_ok(m, la, pw * 2))
			break;
		for (u32 x = 0; x < pw; x += 2)
		{
			u8 a[4], b[4];
			xfb_pair(c, x, c->y0 + (s32)l0, a);
			xfb_pair(c, x, c->y0 + (s32)l1, b);
			for (u32 k = 0; k < 4; k++)
				m->ram[la + x * 2 + k] = (u8)(a[k] + (u32)((mul(MU_CP, b[k] - a[k], 9, t, -8) + 128) >> 8));
		}
		wr += pw * 2;
	}
	return wr;
}

//a color pixel as it's stored : gamma , y in r
static void tex_c(const cpy* c, bool inten, u8 o[4])
{
	gamma(c, o);
	if (inten)
	{
		u8 yuv[3];
		rgb_yuv(o, yuv);
		o[0] = yuv[0];
	}
}

//output pixel (ox , oy) of a texture copy
static void tex_px(cpy* c, bool half, bool inten, u32 ox, u32 oy, u8 o[4])
{
	if (!half)
	{
		filt(c, c->x0 + (s32)ox, c->y0 + (s32)oy, o);
		if (!c->z)
			tex_c(c, inten, o);
		return;
	}
	s32 x = c->x0 + (s32)ox * 2, y = c->y0 + (s32)oy * 2;
	if (c->z)
	{
		u32 z = (src_z(c, x, y) + src_z(c, x + 1, y) + src_z(c, x, y + 1) + src_z(c, x + 1, y + 1) + 2) >> 2;
		o[0] = (u8)(z >> 16);
		o[1] = (u8)(z >> 8);
		o[2] = (u8)z;
		o[3] = 255;
		return;
	}
	u8 p[4][4];
	filt(c, x, y, p[0]);
	filt(c, x + 1, y, p[1]);
	filt(c, x, y + 1, p[2]);
	filt(c, x + 1, y + 1, p[3]);
	for (u32 i = 0; i < 4; i++)
		tex_c(c, inten, p[i]);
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
	for (u32 by = 0; by < nby; by++)
	{
		u32 row = dst + by * stride;
		if (!mdl_ram_ok(m, row, nbx * bsz))
			break;
		for (u32 bx = 0; bx < nbx; bx++)
		{
			u8 blk[64];
			memset(blk, 0, sizeof(blk));
			for (u32 py = 0; py < bh; py++)
				for (u32 px = 0; px < bw; px++)
				{
					u8 o[4];
					tex_px(c, half, inten, bx * bw + px, by * bh + py, o);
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
		wr += nbx * bsz;
		mdl_tc_drop(m, 3, row, row + nbx * bsz);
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
	s32 x0 = mdl_clampi(c->x0, 0, MDL_EFB_W - 1), x1 = mdl_clampi(c->x0 + ((c->x1 - c->x0) | 3), 0, MDL_EFB_W - 1);
	s32 y0 = mdl_clampi(c->y0, 0, MDL_EFB_H - 1), y1 = mdl_clampi(c->y1, 0, MDL_EFB_H - 1);
	for (s32 ty = y0 >> 5; ty <= y1 >> 5; ty++)
		for (s32 tx = x0 >> 5; tx <= x1 >> 5; tx++)
		{
			u32 t = (u32)(ty * MDL_TX + tx);
			s32 bx0 = tx * 32, by0 = ty * 32, by1 = by0 + 31 < MDL_EFB_H - 1 ? by0 + 31 : MDL_EFB_H - 1;
			mdl_tst* s = &m->ts[t];
			if (x0 <= bx0 && x1 >= bx0 + 31 && y0 <= by0 && y1 >= by1)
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
				for (s32 x = ix0; x <= ix1; x++, n++)
				{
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
	u32 wr = xfb ? copy_xfb(&c, st, ctrl) : copy_tex(&c, st, ctrl);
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
