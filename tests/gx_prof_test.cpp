//gx profiler cache models (gx/prof/prf_cache.h) : lru , texture l1 conflicts / invalidate , efb tile cache
//policies (no fetch allocate , fast clear , byte masked write backs , copy reads)
#include "unit.h"
#include "gc/gx/prof/prf_cache.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d : %s\n",__FILE__,__LINE__,#c); } } while(0)

static void t_lru()
{
	pc_cache c;
	CHECK(pc_init(&c, 2, 2, 0));
	bool hit;
	u64 vt;
	pc_get(&c, 10, &hit, &vt, 0);
	CHECK(!hit && vt == ~0ull);
	pc_get(&c, 20, &hit, &vt, 0);
	pc_get(&c, 10, &hit, &vt, 0);
	CHECK(hit);
	//20 is the oldest
	pc_get(&c, 30, &hit, &vt, 0);
	CHECK(!hit && vt == 20);
	CHECK(pc_find(&c, 20) < 0 && pc_find(&c, 10) >= 0 && pc_find(&c, 30) >= 0);
	pc_free(&c);
	//not a power of 2 sets
	CHECK(!pc_init(&c, 6, 2, 0));
	pc_free(&c);
}

static void t_tex()
{
	pc_tex t;
	//8 kb direct mapped : 256 lines , 0 and 256 share a set
	CHECK(pc_tex_init(&t, 8, 1));
	pc_tex_acc(&t, 0);
	pc_tex_acc(&t, 256);
	pc_tex_acc(&t, 0);
	CHECK(t.s.acc == 3 && t.s.miss == 3 && t.s.fill == 96);
	pc_tex_free(&t);
	CHECK(pc_tex_init(&t, 8, 2));
	pc_tex_acc(&t, 0);
	pc_tex_acc(&t, 128);
	pc_tex_acc(&t, 0);
	CHECK(t.s.miss == 2);
	pc_tex_inval(&t);
	pc_tex_acc(&t, 0);
	CHECK(t.s.miss == 3);
	pc_tex_free(&t);
}

static void t_efb_fetch()
{
	pc_efb e;
	//8x8 tiles , 32 kb direct mapped : 128 lines of 256 bytes , tile 128 (x 384 , y 8) shares tile 0's set
	pc_efb_cfg c = { 8, 32, 1, false, true };
	CHECK(pc_efb_init(&e, &c));
	pc_efb_quad(&e, 0, 0, 0, 0, 15, 0);
	CHECK(e.s.miss == 1 && e.s.fill == 0);
	//a read of pixels the line doesn't have fetches it
	pc_efb_quad(&e, 0, 2, 0, 15, 0, 0);
	CHECK(e.s.acc == 2 && e.s.fill == 256);
	//the victim writes back the 2 bursts (rows 0 , 1) w/ dirty pixels
	pc_efb_quad(&e, 0, 384, 8, 0, 15, 0);
	CHECK(e.s.wb == 64 && e.s.fill == 256);
	//z is its own line (key tile * 2 + 1) , in the next set : tile 128's color line stays
	pc_efb_quad(&e, 1, 0, 0, 15, 15, 0);
	CHECK(e.s.fill == 512 && pc_find(&e.k, 1) >= 0 && pc_find(&e.k, 256) >= 0);
	pc_efb_free(&e);
	//tile 8 , 24 , 32 , 64 : not a line of whole 64 bit words of rows
	pc_efb_cfg cb = { 24, 64, 2, false, true };
	CHECK(!pc_efb_init(&e, &cb));
	pc_efb_free(&e);
	cb.tile = 64;
	CHECK(!pc_efb_init(&e, &cb));
	pc_efb_free(&e);
	//w/o no fetch a write miss fetches
	c.nofetch = false;
	CHECK(pc_efb_init(&e, &c));
	pc_efb_quad(&e, 0, 0, 0, 0, 15, 0);
	CHECK(e.s.fill == 256);
	pc_efb_free(&e);
	//32x32 : a quad at the right edge , rows 2 3 (word 1)
	pc_efb_cfg c32 = { 32, 64, 2, false, true };
	CHECK(pc_efb_init(&e, &c32));
	pc_efb_quad(&e, 0, 30, 2, 0, 15, 0);
	pc_efb_quad(&e, 0, 30, 2, 15, 0, 0);
	CHECK(e.s.acc == 2 && e.s.miss == 1 && e.s.fill == 0);
	pc_efb_quad(&e, 0, 28, 2, 1, 0, 0);
	CHECK(e.s.fill == 4096);
	pc_efb_free(&e);
}

static void t_efb_clear()
{
	pc_efb e;
	pc_efb_cfg c = { 8, 32, 1, true, false };
	CHECK(pc_efb_init(&e, &c));
	//a resident dirty line the clear covers is dropped , no write back
	pc_efb_quad(&e, 0, 0, 0, 15, 15, 0);
	CHECK(e.s.fill == 256);
	pc_efb_clear(&e, 0, 0, 0, 15, 15, false);
	CHECK(pc_find(&e.k, 0) < 0 && e.s.wb == 0);
	//a flagged tile : no fetch , the whole line dirty
	pc_efb_quad(&e, 0, 0, 0, 15, 0, 0);
	CHECK(e.s.fill == 256 && e.s.miss == 2);
	pc_efb_quad(&e, 0, 384, 8, 0, 15, 0);
	CHECK(e.s.wb == 256);
	//copies : a flagged tile reads nothing , an other one its bursts in the rect
	pc_efb_copy(&e, 0, 8, 0, 15, 7);
	CHECK(e.s.crd == 0);
	pc_efb_copy(&e, 0, 16, 0, 23, 3);
	CHECK(e.s.crd == 4 * 32);
	//a partial tile clear writes through (here w/ a fetch)
	u64 f = e.s.fill;
	pc_efb_clear(&e, 1, 0, 0, 3, 3, false);
	CHECK(e.s.fill == f + 256);
	pc_efb_free(&e);
	//a clear w/ a channel masked : flagged 2 , a miss on it is dirty w/o a fetch , a read fetches (the old bytes) , on
	//a line here byte masked writes
	pc_efb_cfg cp = { 8, 32, 1, true, true };
	CHECK(pc_efb_init(&e, &cp));
	pc_efb_clear(&e, 0, 0, 0, 7, 7, true);
	CHECK(e.flag[0] == 2 && e.s.fill == 0 && e.s.miss == 0);
	pc_efb_copy(&e, 0, 0, 0, 7, 7);
	CHECK(e.s.crd == 256);
	pc_efb_quad(&e, 0, 0, 0, 0, 1, 0);
	CHECK(!e.flag[0] && e.s.fill == 0 && e.s.miss == 1);
	pc_efb_quad(&e, 0, 0, 0, 2, 0, 0);
	CHECK(e.s.fill == 256);
	pc_efb_clear(&e, 0, 0, 0, 7, 7, true);
	CHECK(!e.flag[0] && pc_find(&e.k, 0) >= 0);
	pc_efb_quad(&e, 0, 384, 8, 0, 15, 0);
	CHECK(e.s.wb == 256);
	//a pending clear stays one
	pc_efb_clear(&e, 0, 8, 0, 15, 7, false);
	pc_efb_clear(&e, 0, 8, 0, 15, 7, true);
	CHECK(e.flag[1] == 1);
	pc_efb_free(&e);
	//w/o fast clear : writes , no fetch w/ nofetch , written back on eviction
	pc_efb_cfg c2 = { 8, 32, 1, false, true };
	CHECK(pc_efb_init(&e, &c2));
	pc_efb_clear(&e, 0, 0, 0, 7, 7, false);
	CHECK(e.s.fill == 0 && e.s.miss == 1);
	pc_efb_quad(&e, 0, 384, 8, 0, 15, 0);
	CHECK(e.s.wb == 256);
	pc_efb_free(&e);
}

//the coalesced queue fetches what quad by quad does (no evictions : the lru order may differ)
static void t_eq()
{
	pc_efb_cfg c = { 8, 128, 4, true, true };
	pc_efb a, b;
	pc_eq q;
	CHECK(pc_efb_init(&a, &c) && pc_efb_init(&b, &c));
	pc_eq_init(&q, 8);
	pc_efb_clear(&a, 1, 0, 0, 31, 31, false);
	pc_efb_clear(&b, 1, 0, 0, 31, 31, false);
	u32 r = 12345;
	for (u32 i = 0; i < 20000; i++)
	{
		r = r * 1103515245 + 12345;
		//runs of 200 quads on one 32x32 region
		u32 x = ((r >> 8) & 30) + (i / 200 & 1) * 32, y = ((r >> 16) & 30) + (i / 400 & 1) * 32, pl = (r >> 24) & 1, rd = (r >> 25) & 15, wr = (r >> 29) & 7;
		u32 pw = (r >> 4) & 15 & ~wr;
		pc_efb_quad(&a, pl, x, y, rd, wr, pw);
		pc_eq_quad(&q, &b, 1, pl, x, y, rd, wr, pw);
	}
	pc_eq_flush(&q, &b, 1);
	CHECK(a.s.fill == b.s.fill && a.s.wb == 0 && b.s.wb == 0);
	pc_efb_copy(&a, 0, 0, 0, 63, 63);
	pc_efb_copy(&b, 0, 0, 0, 63, 63);
	CHECK(a.s.fill == b.s.fill && a.s.crd == b.s.crd);
	pc_efb_flush(&a, false);
	pc_efb_flush(&b, false);
	CHECK(a.s.wb == b.s.wb && a.s.wb);
	pc_efb_free(&a);
	pc_efb_free(&b);
}

//byte masked (partial) writes : dirty w/o a fetch , a later read of them fetches , written back
static void t_efb_partial()
{
	pc_efb e;
	pc_efb_cfg c = { 8, 32, 1, false, true };
	CHECK(pc_efb_init(&e, &c));
	pc_efb_quad(&e, 0, 0, 0, 0, 0, 15);
	CHECK(e.s.miss == 1 && e.s.fill == 0);
	pc_efb_quad(&e, 0, 0, 0, 1, 0, 0);
	CHECK(e.s.fill == 256);
	//fully written pixels after a partial write are valid
	pc_efb_quad(&e, 0, 384, 8, 0, 0, 15);
	CHECK(e.s.wb == 64);
	pc_efb_quad(&e, 0, 384, 8, 0, 15, 0);
	pc_efb_quad(&e, 0, 384, 8, 15, 0, 0);
	CHECK(e.s.fill == 256);
	pc_efb_free(&e);
}

//segment end : every dirty burst written back , z dropped w/ zdead , the lines gone
static void t_efb_flush()
{
	pc_efb e;
	pc_efb_cfg c = { 32, 4096, 4, true, true };
	CHECK(pc_efb_init(&e, &c));
	pc_efb_clear(&e, 0, 0, 0, 639, 527, false);
	pc_efb_clear(&e, 1, 0, 0, 639, 527, false);
	pc_efb_quad(&e, 0, 0, 0, 0, 15, 0);
	pc_efb_quad(&e, 1, 0, 0, 15, 15, 0);
	CHECK(e.s.fill == 0);
	//the flagged tiles came in whole (the clear value) : the color line's 128 bursts , z dropped (zdead)
	pc_efb_flush(&e, true);
	CHECK(e.s.wb == 4096 && pc_find(&e.k, 0) < 0);
	pc_efb_quad(&e, 0, 0, 0, 15, 0, 0);
	CHECK(e.s.fill == 4096);
	pc_efb_flush(&e, false);
	CHECK(e.s.wb == 4096);
	pc_efb_free(&e);
}

static int gx_prof_tests()
{
	fails = 0;
	t_lru();
	t_tex();
	t_efb_fetch();
	t_efb_clear();
	t_eq();
	t_efb_partial();
	t_efb_flush();
	return fails;
}
UNIT_TEST(gx_prof, gx_prof_tests);
