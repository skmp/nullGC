//compare backend (--gx-backend sw+webgpu) : the sw and webgpu backends on the same stream , the whole efb
//(color + z words) compared after every draw/op/sync (--gx-compare every) or every sync (sync , default) .
//the first mismatch is reported (pixel , both values , the draw count , the state seq) , both efbs dumped
//as ppm when --gx-compare-dump prefix is given (prefix_sw.ppm , prefix_webgpu.ppm , the z buffers as
//prefix_sw_z.ppm , prefix_webgpu_z.ppm , top 8 bits) . peek reads the sw efb , poke writes both .
//both backends write efb copies to guest ram (sw first , webgpu last : later frames show the webgpu output)
#include "wg.h"
#include "gc/gx/gx_cp.h"
#include "gc/gx/sw/sw_int.h"
#include "gc/gc_config.h"

static bool every, bad;
static u32 ndraw, nop, nsync, nchk, last_seq;
static u32* wfb;

static bool cmp_init()
{
	every = gc_cfg.gx_compare && strcmp(gc_cfg.gx_compare, "every") == 0;
	if (gc_cfg.gx_compare && !every && strcmp(gc_cfg.gx_compare, "sync") != 0)
	{
		printf("gx: --gx-compare every|sync\n");
		return false;
	}
	wfb = (u32*)malloc(WG_FB_BYTES);
	return wfb && gx_be_sw.init() && gx_be_webgpu.init();
}

static void cmp_reset()
{
	gx_be_sw.reset();
	gx_be_webgpu.reset();
	ndraw = nop = nsync = nchk = 0;
	bad = false;
}

static void cmp_term()
{
	if (nchk && !bad)
		printf("gx-compare: %u checks ok (%u draws , %u ops , %u syncs)\n", nchk, ndraw, nop, nsync);
	gx_be_webgpu.term();
	gx_be_sw.term();
	free(wfb);
	wfb = 0;
}

static void dump(const char* sfx, const u32* fb, bool z)
{
	char n[512];
	snprintf(n, sizeof(n), "%s_%s%s.ppm", gc_cfg.gx_compare_dump, sfx, z ? "_z" : "");
	FILE* f = fopen(n, "wb");
	if (!f)
		return;
	fprintf(f, "P6\n%d %d\n255\n", GX_EFB_W, GX_EFB_H);
	u32 fmt = sw_fmt(&gx_bp);
	for (u32 i = 0; i < GX_EFB_W * GX_EFB_H; i++)
	{
		u8 c[4];
		if (z)
			c[0] = c[1] = c[2] = (u8)(fb[i + GX_EFB_W * GX_EFB_H] >> 16);
		else
			sw_efb_dec(fmt, fb[i], c);
		fwrite(c, 1, 3, f);
	}
	fclose(f);
	printf("gx-compare: wrote %s\n", n);
}

static void check(const char* what)
{
	if (bad)
		return;
	nchk++;
	sw_wait();
	wg_fb_copy(wfb);
	const u32 np = GX_EFB_W * GX_EFB_H;
	u32 first = ~0u, cnt = 0;
	for (u32 i = 0; i < np * 2; i++)
		if (wfb[i] != sw_efb[i])
		{
			first = first == ~0u ? i : first;
			cnt++;
		}
	if (!cnt)
		return;
	bad = true;
	bool z = first >= np;
	u32 p = z ? first - np : first;
	printf("gx-compare: first mismatch after %s (draw %u , op %u , sync %u , state seq %u) : pixel %u,%u %s sw 0x%06X webgpu 0x%06X "
	       "(%u words differ)\n",
	       what, ndraw, nop, nsync, last_seq, p % GX_EFB_W, p / GX_EFB_W, z ? "z" : "color", sw_efb[first], wfb[first], cnt);
	if (gc_cfg.gx_compare_dump)
	{
		dump("sw", sw_efb, false);
		dump("webgpu", wfb, false);
		dump("sw", sw_efb, true);
		dump("webgpu", wfb, true);
	}
}

static void cmp_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	gx_be_sw.draw(st, t, n);
	gx_be_webgpu.draw(st, t, n);
	ndraw++;
	last_seq = st->seq;
	if (every)
		check("draw");
}

static void cmp_op(const gx_snap* st, u32 reg)
{
	gx_be_sw.op(st, reg);
	gx_be_webgpu.op(st, reg);
	nop++;
	last_seq = st->seq;
	if (every)
		check("op");
}

static void cmp_sync()
{
	gx_be_sw.sync();
	gx_be_webgpu.sync();
	nsync++;
	check("sync");
}

static u32 cmp_peek(u32 x, u32 y, bool z)
{
	return gx_be_sw.peek(x, y, z);
}

static void cmp_poke(u32 x, u32 y, bool z, u32 v)
{
	gx_be_sw.poke(x, y, z, v);
	gx_be_webgpu.poke(x, y, z, v);
}

static void cmp_bbox_set(u32 i, u32 lo, u32 hi)
{
	gx_be_sw.bbox_set(i, lo, hi);
	gx_be_webgpu.bbox_set(i, lo, hi);
}

static void cmp_bbox_get(u16 v[4])
{
	u16 w[4];
	gx_be_sw.bbox_get(v);
	gx_be_webgpu.bbox_get(w);
	if (!bad && memcmp(v, w, sizeof(w)))
	{
		bad = true;
		printf("gx-compare: bounding box differs (draw %u , op %u , sync %u) : sw %u %u %u %u webgpu %u %u %u %u\n", ndraw, nop, nsync, v[0], v[1],
		       v[2], v[3], w[0], w[1], w[2], w[3]);
	}
}

gx_backend gx_be_cmp = {
	"sw+webgpu",
	cmp_init,
	cmp_reset,
	cmp_term,
	cmp_draw,
	cmp_op,
	cmp_sync,
	cmp_peek,
	cmp_poke,
	cmp_bbox_set,
	cmp_bbox_get,
};
