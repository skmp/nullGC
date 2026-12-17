//transform unit (module xf/) : position/normal transform , projection , lighting , texgen , post transform
//register layouts from the public xf register descriptions (yagcd) , the lighting/texgen model as the gx
//api documents it (channel ctrl , attenuation , diffuse fn , texgen kinds) . our own choices are marked
//math : positions (matrix , projection , viewport , clipper) in the hw's truncating 24 bit arithmetic (xf_fp.h , as
//measured on a wii) ; lighting , normals and texgen weren't measured and are ieee single in a fixed order
//(-ffp-contract=off) , only sqrtf from libm . same bits on every host
#include "xf.h"
#include "xf_int.h"
#include "xf_fp.h"
#include "gc/gx/gx_cp.h"
#include <math.h>
#include <stdlib.h>

#define XF_MAX_VTX 65536

xf_state xf_st;
static xf_vert* xbuf;

//channel ctrl (XF_COLOR_CTRL0/XF_ALPHA_CTRL0 + chan)
#define CC_MATSRC 0x1//material from the vertex color (else the material reg)
#define CC_LIGHT 0x2//lighting on
#define CC_AMBSRC 0x40//ambient from the vertex color (else the ambient reg)
#define CC_DIFF(c) (((c) >> 7) & 3)//diffuse fn : 0 none 1 sign 2 clamp
#define CC_ATTN 0x200//attenuation on
#define CC_SPOT 0x400//attenuation : 0 specular , 1 spot (distance + angle)
#define CC_LMASK(c) ((((c) >> 2) & 15) | (((c) >> 7) & 0xF0))//lights 0-3 (bits 2-5) , 4-7 (bits 11-14)

//texgen ctrl (XF_TEXGEN + coord)
#define TG_STQ 0x2//3 row matrix (else 2 rows , q = 1)
#define TG_ABC1 0x4//input (a b c 1) , else (a b 1 1)
#define TG_TYPE(t) (((t) >> 4) & 7)//0 regular 1 emboss 2 color0 3 color1
#define TG_ROW(t) (((t) >> 7) & 31)//source : 0 pos 1 nrm 2 colors 3 binormal 4 tangent 5-12 tex0-7
#define TG_EMB_SRC(t) (((t) >> 12) & 7)
#define TG_EMB_LIGHT(t) (((t) >> 15) & 7)
//post transform (XF_POST + coord)
#define PT_MTX(p) ((p) & 63)//rows of XF_POST_MTX
#define PT_NORM 0x100//normalize (s t q) first

//light , 16 words at XF_LIGHTS : 0-2 unused , 3 color rgba , 4-6 cos atten a0-a2 , 7-9 dist atten k0-k2 ,
//10-12 position , 13-15 direction (spot) / half angle (specular) , all in eye space
struct xf_light
{
	f32 c[4];//0-1
	f32 a[3], k[3];
	f32 pos[3], dir[3];
};

//the per draw decode
static struct
{
	u32 vcd_lo;
	u32 midx_a, midx_b;
	f32 proj[6];
	bool ortho;
	u32 cctl[2][2];//[chan][color , alpha]
	f32 amb[2][4], mat[2][4];
	u32 tg[8], post[8];
	bool dual;
	xf_light lt[8];
} d;

static INLINE f32 xmem(u32 a)
{
	return gx_xf_f32(a & (XF_MEM_SIZE - 1));
}

static void rgba(u32 v, f32* o)
{
	for (u32 i = 0; i < 4; i++)
		o[i] = (f32)((v >> (24 - i * 8)) & 0xFF) / 255.0f;
}

static void decode()
{
	d.vcd_lo = gx_cpr.vcd[0];
	d.midx_a = gx_xf_reg(XF_MATIDX_A);
	d.midx_b = gx_xf_reg(XF_MATIDX_B);
	for (u32 i = 0; i < 6; i++)
	{
		d.proj[i] = gx_xf_f32(XF_PROJ + i);
		xf_st.vp[i] = gx_xf_f32(XF_VIEWPORT + i);
	}
	d.ortho = gx_xf_reg(XF_PROJ_TYPE) & 1;
	xf_st.ncol = gx_xf_reg(XF_NUM_COLORS) & 3;
	if (xf_st.ncol > 2)
		xf_st.ncol = 2;
	xf_st.ntex = gx_xf_reg(XF_NUM_TEXGENS) & 15;
	if (xf_st.ntex > 8)
		xf_st.ntex = 8;
	for (u32 c = 0; c < 2; c++)
	{
		d.cctl[c][0] = gx_xf_reg(XF_COLOR_CTRL0 + c);
		d.cctl[c][1] = gx_xf_reg(XF_ALPHA_CTRL0 + c);
		rgba(gx_xf_reg(XF_AMBIENT0 + c), d.amb[c]);
		rgba(gx_xf_reg(XF_MATERIAL0 + c), d.mat[c]);
	}
	d.dual = gx_xf_reg(XF_DUALTEX) & 1;
	for (u32 i = 0; i < 8; i++)
	{
		d.tg[i] = gx_xf_reg(XF_TEXGEN + i);
		d.post[i] = gx_xf_reg(XF_POST + i);
		xf_light* l = &d.lt[i];
		u32 b = XF_LIGHTS + i * 16;
		rgba(gx_xf.mem[b + 3], l->c);
		for (u32 k = 0; k < 3; k++)
		{
			l->a[k] = xmem(b + 4 + k);
			l->k[k] = xmem(b + 7 + k);
			l->pos[k] = xmem(b + 10 + k);
			l->dir[k] = xmem(b + 13 + k);
		}
	}
	u32 gm = gx_bp.bp[BP_GENMODE];
	xf_st.cull = (gm >> 14) & 3;
	xf_st.line_pt = gx_bp.bp[BP_LINE_PT];
	//texcoord offsets for lines/points , per coord in the s scale reg (bit 18 lines , 19 points)
	xf_st.tc_ofs = 0;
	for (u32 i = 0; i < 8; i++)
	{
		u32 s = gx_bp.bp[BP_TC_SCALE + i * 2];
		xf_st.tc_ofs |= ((s >> 18) & 1) << i | ((s >> 19) & 1) << (8 + i);
	}
}

static INLINE f32 dot3(const f32* a, const f32* b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

//v scaled to unit length , a zero vector stays zero
static void norm3(f32* v)
{
	f32 l = dot3(v, v);
	if (l > 0)
	{
		f32 r = 1.0f / sqrtf(l);
		v[0] *= r;
		v[1] *= r;
		v[2] *= r;
	}
}

//row r of a 4 column matrix at xf word a , times (x y z w)
static INLINE f32 row4(u32 a, const f32* v)
{
	return xmem(a) * v[0] + xmem(a + 1) * v[1] + xmem(a + 2) * v[2] + xmem(a + 3) * v[3];
}

//the same for a position (w = 1) , the hw's arithmetic and order
static INLINE f32 row_pos(u32 a, const f32* v)
{
	return xf_add(xf_add(xf_mul(v[0], xmem(a)), xf_mul(v[1], xmem(a + 1))), xf_add(xf_mul(v[2], xmem(a + 2)), xmem(a + 3)));
}

//3x3 normal matrix at a times v
static void nrm_xf(u32 a, const f32* v, f32* o)
{
	for (u32 r = 0; r < 3; r++)
		o[r] = xmem(a + r * 3) * v[0] + xmem(a + r * 3 + 1) * v[1] + xmem(a + r * 3 + 2) * v[2];
}

//k0 + k1 x + k2 x2 , zero coefficients add nothing (not 0 * inf)
static INLINE f32 poly2(const f32* k, f32 x, f32 x2)
{
	return k[0] + (k[1] != 0 ? k[1] * x : 0.0f) + (k[2] != 0 ? k[2] * x2 : 0.0f);
}

//one lighting channel , components [c0 , c1) (rgb : 0-3 , alpha : 3-4) , result 0-1
//lit = clamp(ambient + sum over the light mask of atten * diffuse * light color , 0 , 1) , out = material * lit
//our choices where the documentation is silent : the normal is renormalized after the normal matrix ,
//a zero attenuation denominator gives no light , spot/specular cosines and the angular term clamp at 0 ,
//specular uses the half angle (dir words) and is 0 when the light is behind the surface ,
//a zero coefficient drops its term (spot off lights , a = 1 0 0 , can leave the dir words unset : 0 * a huge
//cos^2 would be nan) and a light whose term is still not a number adds nothing (the ambient stays)
static void light(u32 ctl, u32 ch, const f32* vc, const f32* pe, const f32* n, u32 c0, u32 c1, f32* out)
{
	f32 l[4];
	for (u32 c = c0; c < c1; c++)
	{
		out[c] = (ctl & CC_MATSRC) ? vc[c] : d.mat[ch][c];
		l[c] = (ctl & CC_AMBSRC) ? vc[c] : d.amb[ch][c];
	}
	if (!(ctl & CC_LIGHT))
		return;
	u32 mask = CC_LMASK(ctl);
	u32 df = CC_DIFF(ctl);
	for (u32 i = 0; i < 8; i++)
	{
		if (!(mask & (1 << i)))
			continue;
		const xf_light* lt = &d.lt[i];
		f32 ld[3] = { lt->pos[0] - pe[0], lt->pos[1] - pe[1], lt->pos[2] - pe[2] };
		f32 d2 = dot3(ld, ld);
		f32 dist = sqrtf(d2);
		if (dist > 0)
		{
			f32 r = 1.0f / dist;
			ld[0] *= r;
			ld[1] *= r;
			ld[2] *= r;
		}
		f32 nl = dot3(n, ld);
		f32 att = 1.0f;
		if (ctl & CC_ATTN)
		{
			f32 cs, num, den;
			if (ctl & CC_SPOT)
			{
				cs = dot3(ld, lt->dir);
				if (cs < 0)
					cs = 0;
				den = poly2(lt->k, dist, d2);
			}
			else
			{
				cs = nl > 0 ? dot3(n, lt->dir) : 0.0f;
				if (cs < 0)
					cs = 0;
				den = poly2(lt->k, cs, cs * cs);
			}
			num = poly2(lt->a, cs, cs * cs);
			if (num < 0)
				num = 0;
			att = den != 0 ? num / den : 0.0f;
		}
		f32 dif = 1.0f;
		if (df == 1)
			dif = nl;
		else if (df >= 2)
			dif = nl > 0 ? nl : 0.0f;
		f32 f = att * dif;
		for (u32 c = c0; c < c1; c++)
		{
			f32 t = f * lt->c[c];
			if (t == t)
				l[c] += t;
		}
	}
	for (u32 c = c0; c < c1; c++)
	{
		f32 v = l[c];
		v = v > 0 ? (v < 1 ? v : 1.0f) : 0.0f;
		out[c] = out[c] * v;
	}
}

//matrix index (rows of XF_POS_MTX) of texgen i : the vertex's when the vcd has it , else the xf reg
static INLINE u32 tex_midx(const gx_vtx* v, u32 i)
{
	if (VCD_TEXMTXIDX(d.vcd_lo, i))
		return v->texmtx[i] & 63;
	return i < 4 ? (d.midx_a >> (6 + i * 6)) & 63 : (d.midx_b >> ((i - 4) * 6)) & 63;
}

//texgens , after lighting (color texgens use the lit channels)
//regular : source row through the texture matrix (2 or 3 rows) , then the dual tex post matrix (3 rows ,
//optionally on the normalized (s t q)) when XF_DUALTEX is on
//emboss : the source texgen's (s t q) + the eye space light direction dotted w/ the transformed binormal (s)
//and tangent (t) , no post transform (our choice) ; color : (r g 1) of the lit channel , no post transform
static void texgen(const gx_vtx* v, const f32* pe, const f32* bt, const f32* tt, xf_vert* o)
{
	f32* oc = &o->a[XV_T];
	for (u32 i = 0; i < 8 * 3; i++)
		oc[i] = 0;
	for (u32 i = 0; i < xf_st.ntex; i++)
	{
		u32 tg = d.tg[i];
		f32* t = &oc[i * 3];
		u32 ty = TG_TYPE(tg);
		if (ty == 1)
		{
			const xf_light* lt = &d.lt[TG_EMB_LIGHT(tg)];
			f32 ld[3] = { lt->pos[0] - pe[0], lt->pos[1] - pe[1], lt->pos[2] - pe[2] };
			norm3(ld);
			const f32* s = &oc[TG_EMB_SRC(tg) * 3];
			t[0] = s[0] + dot3(ld, bt);
			t[1] = s[1] + dot3(ld, tt);
			t[2] = s[2];
			continue;
		}
		if (ty == 2 || ty == 3)
		{
			const f32* c = &o->a[XV_C + (ty - 2) * 4];
			t[0] = c[0] / 256.0f;
			t[1] = c[1] / 256.0f;
			t[2] = 1.0f;
			continue;
		}
		f32 in[4] = { 0, 0, 0, 1.0f };
		u32 row = TG_ROW(tg);
		switch (row)
		{
		case 0:
			memcpy(in, v->pos, 12);
			break;
		case 1:
			memcpy(in, v->nrm, 12);
			break;
		case 2:
			for (u32 k = 0; k < 3; k++)
				in[k] = (f32)v->clr[0][k] / 255.0f;
			break;
		case 3:
			memcpy(in, v->bin, 12);
			break;
		case 4:
			memcpy(in, v->tan, 12);
			break;
		default:
			if (row <= 12)
			{
				in[0] = v->tex[row - 5][0];
				in[1] = v->tex[row - 5][1];
				in[2] = 1.0f;
			}
			break;
		}
		if (!(tg & TG_ABC1))
			in[2] = 1.0f;
		u32 m = tex_midx(v, i) * 4;
		t[0] = row4(m, in);
		t[1] = row4(m + 4, in);
		t[2] = (tg & TG_STQ) ? row4(m + 8, in) : 1.0f;
		if (d.dual)
		{
			u32 p = d.post[i];
			f32 q[4] = { t[0], t[1], t[2], 1.0f };
			if (p & PT_NORM)
				norm3(q);
			u32 pm = XF_POST_MTX + PT_MTX(p) * 4;
			t[0] = row4(pm, q);
			t[1] = row4(pm + 4, q);
			t[2] = row4(pm + 8, q);
		}
	}
}

static void xf_vertex(const gx_vtx* v, xf_vert* o)
{
	u32 pn = VCD_PNMTXIDX(d.vcd_lo) ? v->pnmtx & 63 : d.midx_a & 63;
	u32 pm = XF_POS_MTX + pn * 4;
	f32 pe[3];
	for (u32 r = 0; r < 3; r++)
		pe[r] = row_pos(pm + r * 4, v->pos);
	//projection , clip space z is -w (near) .. 0 (far)
	f32* c = &o->a[XV_P];
	const f32* pj = d.proj;
	if (d.ortho)
	{
		c[0] = xf_add(xf_mul(pj[0], pe[0]), pj[1]);
		c[1] = xf_add(xf_mul(pj[2], pe[1]), pj[3]);
		c[3] = 1.0f;
	}
	else
	{
		c[0] = xf_add(xf_mul(pj[0], pe[0]), xf_mul(pj[1], pe[2]));
		c[1] = xf_add(xf_mul(pj[2], pe[1]), xf_mul(pj[3], pe[2]));
		c[3] = -pe[2];
	}
	c[2] = xf_add(xf_mul(pj[4], pe[2]), pj[5]);
	//normal (+ binormal/tangent) to eye space , normal matrix (pn & 31)
	u32 nm = XF_NRM_MTX + (pn & 31) * 3;
	f32 n[3], bt[3], tt[3];
	nrm_xf(nm, v->nrm, n);
	norm3(n);
	nrm_xf(nm, v->bin, bt);
	nrm_xf(nm, v->tan, tt);
	//colors
	for (u32 ch = 0; ch < 2; ch++)
	{
		f32* oc = &o->a[XV_C + ch * 4];
		if (ch >= xf_st.ncol)
		{
			oc[0] = oc[1] = oc[2] = oc[3] = 0;
			continue;
		}
		f32 vc[4], r[4];
		for (u32 k = 0; k < 4; k++)
			vc[k] = xf_mul((f32)v->clr[ch][k], 1.0f / 255.0f);
		light(d.cctl[ch][0], ch, vc, pe, n, 0, 3, r);
		light(d.cctl[ch][1], ch, vc, pe, n, 3, 4, r);
		for (u32 k = 0; k < 4; k++)
			oc[k] = r[k] * 256.0f;
	}
	texgen(v, pe, bt, tt, o);
	xf_codes(o);
}

bool xf_init()
{
	xbuf = (xf_vert*)malloc(XF_MAX_VTX * sizeof(xf_vert));
	return xbuf != 0;
}

void xf_reset()
{
	memset(&d, 0, sizeof(d));
	memset(&xf_st, 0, sizeof(xf_st));
}

void xf_term()
{
	free(xbuf);
	xbuf = 0;
}

//the state is decoded at each draw , nothing cached
void xf_changed(u32 addr, u32 n)
{
}

void xf_draw(u32 prim, const gx_vtx* v, u32 n)
{
	if (n > XF_MAX_VTX)
		n = XF_MAX_VTX;
	if (!n)
		return;
	decode();
	for (u32 i = 0; i < n; i++)
		xf_vertex(&v[i], &xbuf[i]);
	xf_assemble(prim, xbuf, n);
}
