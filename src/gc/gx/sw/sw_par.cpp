//deferred tile parallel rasterization (--gx-sw-threads n , n > 1 , sw_int.h)
//
//queue : a draw (sw_par_draw) sets its prims up (sw_prim , the serial path's setup and fast path choice) into
//the open batch , each w/ the index of a copy of the draw's state (gx_prim st -> sw_ds + its own tev/tex
//contexts , a new copy per state change) , and puts the prim's index on the list of every 32x32 tile its bbox
//touches (gx_bin's rule) . a batch runs on n worker threads (+ the thread waiting for it) : they take whole
//tiles (an atomic counter over the tiles w/ prims , empty tiles cost nothing) and run each one's prims in list
//order (sw_tile_prim) . same bits as the serial path : every efb pixel is in one tile and a pixel reads / writes
//only its own color and z words (quads are 2x2 aligned , tiles 32x32) , so each pixel sees the same prims in the
//same order (submission order) w/ the same state . the fast paths' constant shading memo (sw_cst) is per prim
//and tile here (the serial path keeps it for the prim's other tiles : the same values , one tev_shade of the
//same quad)
//
//textures : the texture cache changes only on this thread , in the serial path's order , at submit ; workers
//sample frozen tex copies (tex_copy) : the images the draw's maps had at submit , no cache lookup , decode or
//drop . the cache frees what it drops only at sw_wait (tex_hold) , so a queued draw's images stay . guest ram
//and tmem are read only by decodes , on this thread , when the serial path would read them : so a cpu write to
//texture ram after the draw (after a draw done sync , say) can't reach a queued draw , and tmem loads , texture
//invalidates don't wait for the queue . what the serial path does to the cache in a draw : nothing if no quad
//reaches the tev , else at the first one tev_shade samples / touches every map in tev_maps order , each a hit or
//a miss (decode , insert , and a drop first when over budget) ; later quads , later draws w/ the same images ,
//only hit (a drop between would change that , a miss never drops while tex_room says so : see below) . per draw :
//  every map resolves (tev_resolve , hits) : no change to the cache whatever the quads do , queued
//  misses that may drop (!tex_room) : sw_wait , serial (the serial path itself)
//  misses , no early z test that can fail (no z , not early , or always) : a quad reaches the tev iff the draw
//    covers a pixel on a tlines line (sw_prim_covered , the setup run twice , only for these draws) : covered ,
//    one tev_touch pass does what the first quad would (no drop) , then every map resolves , queued ; not covered
//    (or z never , no tlines) : the draw writes nothing and the cache stays , skipped , but w/ the bounding box
//    counting coverage (bb_cov) : serial
//  misses , early z (or covered not known) : sw_wait , the draw is queued alone w/ the missing images decoded
//    into its tex copy (tex_private , the same bits the misses would decode now) , runs , then they go into the
//    cache iff a sample / touch used them (tex_commit) . sw_wait again
//
//flush points (sw_wait : the queue runs , everything is in the efb when it returns) : BP_COPY (reads the efb) ,
//efb peek / poke , reset , term , the miss cases above , a test sampler / shade hook , the sw+webgpu compare and
//tests (read sw_efb) . the trace and golden vectors (sw_trace , sw_gold) run serially (no queue) . draw done /
//token (sw_par_sync) don't wait : the cpu sees the efb only through copies and peek , and texture inputs are
//fixed at submit , so the sync's ack needn't wait for the queue ; the open batch starts there when the workers
//are idle and it has enough work , rasterization overlaps the cpu (--gx-inline) or the gx thread's parsing
//
//batches : two , one open (draws go there) and at most one running ; the open one starts at a sync (above) ,
//when it's full (prims , states : after the running one) and at sw_wait . the arrays grow to what the game needs
//and stay (no allocation per draw once there) . the images the cache dropped (tex_hold) are freed at sw_wait , at a
//sync w/ nothing queued or running , and before a draw when they'd take the cache past its budget
#include "sw_int.h"
#include "gc/gx/setup/setup.h"
#include "platform/plat.h"

#define PAR_THR_MAX 64
#define PAR_PRIMS 8192//prims per batch
#define PAR_STATES 512//state copies per batch
#define PAR_KICK (32 * 1024)//bbox pixels queued before a sync starts a batch

struct par_batch
{
	//state copies
	sw_ds* st;
	tev_ctx** tev;
	tex_ctx** tex;
	u32 nst, cst, nalloc;//used , capacity , tev/tex contexts allocated
	u32 seq, ep;//sw_ds0's state seq , tex_epoch of st[nst - 1]
	//prims
	gx_prim* p;
	sw_fp* f;
	u32 np, cp;
	u32 work;//bbox pixels
	//tile lists
	u32* tl[GX_TILES];
	u32 tn[GX_TILES], tc[GX_TILES];
	u32 tiles[GX_TILES];//tiles w/ prims , in first use order
	u32 nt;
};

bool sw_par;
static u32 q_maxp = PAR_PRIMS, q_maxs = PAR_STATES;
static par_batch q_b[2];
static par_batch* q_open;
static par_batch* q_run;//started , not waited for yet

//workers . w_active counts the ones between seeing a batch and leaving it : 0 (w_mtx) means no one touches
//w_b , w_next or the efb , a new batch starts only then
static plat_thread* w_thr[PAR_THR_MAX];
static u32 w_n;
static plat_mutex* w_mtx;
static plat_cond* w_go;//a batch started (w_gen) , or stop
static plat_cond* w_done;//w_active went 0
static u32 w_gen, w_active;
static bool w_stop;
static const par_batch* w_b;//the running batch
static u32 w_nt;
static u32 w_next, w_fin;//the next tile to take (index in tiles) , tiles done

static void tile_run(const par_batch* b, u32 t)
{
	s32 tx0 = (s32)(t % GX_TILES_X) * GX_TILE, ty0 = (s32)(t / GX_TILES_X) * GX_TILE;
	const u32* l = b->tl[t];
	for (u32 j = 0, n = b->tn[t]; j < n; j++)
	{
		const gx_prim* p = &b->p[l[j]];
		const sw_ds* s = &b->st[p->st];
		const sw_fp* f = &b->f[l[j]];
		sw_cst k;
		if (s->fast)
			k = f->k;
		sw_tile_prim(s, p, f, &k, tx0, ty0);
	}
	sw_bb_flush();
}

//takes tiles until there are none
static void run(const par_batch* b, u32 nt)
{
	for (;;)
	{
		u32 i = __atomic_fetch_add(&w_next, 1, __ATOMIC_RELAXED);
		if (i >= nt)
			break;
		tile_run(b, b->tiles[i]);
		__atomic_fetch_add(&w_fin, 1, __ATOMIC_RELEASE);
	}
}

static u32 worker(void* param)
{
	u32 seen = 0;
	plat_mutex_lock(w_mtx);
	for (;;)
	{
		while (!w_stop && w_gen == seen)
			plat_cond_wait(w_go, w_mtx);
		if (w_stop)
			break;
		seen = w_gen;
		const par_batch* b = w_b;
		u32 nt = w_nt;
		__atomic_store_n(&w_active, w_active + 1, __ATOMIC_RELAXED);
		plat_mutex_unlock(w_mtx);
		run(b, nt);
		plat_mutex_lock(w_mtx);
		__atomic_store_n(&w_active, w_active - 1, __ATOMIC_RELAXED);
		if (!w_active)
			plat_cond_broadcast(w_done);
	}
	plat_mutex_unlock(w_mtx);
	return 0;
}

static void batch_clear(par_batch* b)
{
	for (u32 i = 0; i < b->nt; i++)
		b->tn[b->tiles[i]] = 0;
	b->nt = 0;
	b->np = 0;
	b->nst = 0;
	b->work = 0;
}

//b (w/ tiles) runs on the workers
static void start(par_batch* b)
{
	plat_mutex_lock(w_mtx);
	while (w_active)
		plat_cond_wait(w_done, w_mtx);
	w_b = b;
	w_nt = b->nt;
	__atomic_store_n(&w_next, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&w_fin, 0, __ATOMIC_RELAXED);
	w_gen++;
	//as many workers as there are tiles
	if (b->nt >= w_n)
		plat_cond_broadcast(w_go);
	else
		for (u32 i = 0; i < b->nt; i++)
			plat_cond_signal(w_go);
	plat_mutex_unlock(w_mtx);
	q_run = b;
}

//the running batch is in the efb , this thread helps
static void finish()
{
	if (!q_run)
		return;
	run(q_run, q_run->nt);
	plat_mutex_lock(w_mtx);
	while (w_active)
		plat_cond_wait(w_done, w_mtx);
	plat_mutex_unlock(w_mtx);
	batch_clear(q_run);
	q_run = 0;
}

//the open batch starts (after the running one) , the other one opens
static void rotate()
{
	finish();
	par_batch* b = q_open;
	q_open = b == &q_b[0] ? &q_b[1] : &q_b[0];
	if (b->nt)
		start(b);
	else
		batch_clear(b);
}

void sw_wait()
{
	if (!sw_par)
		return;
	finish();
	if (q_open->nt)
	{
		start(q_open);
		finish();
	}
	else
		batch_clear(q_open);
	//no frozen copy left
	tex_release();
}

void sw_par_sync()
{
	//the running batch done and left by every worker (else the next sync)
	if (q_run && (__atomic_load_n(&w_fin, __ATOMIC_ACQUIRE) < q_run->nt || __atomic_load_n(&w_active, __ATOMIC_RELAXED)))
		return;
	if (q_open->work >= PAR_KICK)
	{
		rotate();
		return;
	}
	//nothing queued : no frozen copy left (one made w/o prims is never used again , a drop bumps the epoch)
	finish();
	if (!q_open->np)
		tex_release();
}

//a copy of sw_ds0 (state set up , textures resolved) , false : no memory
static bool state_new(par_batch* b, u32 seq)
{
	if (b->nst == b->cst)
	{
		u32 c = b->cst ? b->cst * 2 : 16;
		sw_ds* st = (sw_ds*)realloc(b->st, c * sizeof(sw_ds));
		if (st)
			b->st = st;
		tev_ctx** tv = (tev_ctx**)realloc(b->tev, c * sizeof(tev_ctx*));
		if (tv)
			b->tev = tv;
		tex_ctx** tx = (tex_ctx**)realloc(b->tex, c * sizeof(tex_ctx*));
		if (tx)
			b->tex = tx;
		if (!st || !tv || !tx)
			return false;
		b->cst = c;
	}
	u32 i = b->nst;
	if (i == b->nalloc)
	{
		b->tev[i] = tev_create();
		b->tex[i] = tex_create();
		if (!b->tev[i] || !b->tex[i])
		{
			if (b->tev[i])
				tev_destroy(b->tev[i]);
			if (b->tex[i])
				tex_destroy(b->tex[i]);
			return false;
		}
		b->nalloc++;
	}
	tev_copy(b->tev[i], sw_tev);
	tex_copy(b->tex[i], sw_tex);
	b->st[i] = sw_ds0;
	b->st[i].tev = b->tev[i];
	b->st[i].tex = b->tex[i];
	b->seq = seq;
	b->ep = tex_epoch();
	b->nst++;
	return true;
}

static bool prims_grow(par_batch* b)
{
	u32 c = b->cp ? b->cp * 2 : 256;
	gx_prim* p = (gx_prim*)realloc(b->p, c * sizeof(gx_prim));
	if (p)
		b->p = p;
	sw_fp* f = (sw_fp*)realloc(b->f, c * sizeof(sw_fp));
	if (f)
		b->f = f;
	if (!p || !f)
		return false;
	b->cp = c;
	return true;
}

//prim i on its bbox's tiles
static bool bin(par_batch* b, u32 i)
{
	const gx_prim* p = &b->p[i];
	for (s32 ty = p->y0 / GX_TILE; ty <= p->y1 / GX_TILE; ty++)
		for (s32 tx = p->x0 / GX_TILE; tx <= p->x1 / GX_TILE; tx++)
		{
			u32 t = (u32)(ty * GX_TILES_X + tx);
			if (b->tn[t] == b->tc[t])
			{
				u32 c = b->tc[t] ? b->tc[t] * 2 : 64;
				u32* l = (u32*)realloc(b->tl[t], c * 4);
				if (!l)
					return false;
				b->tl[t] = l;
				b->tc[t] = c;
			}
			if (!b->tn[t])
				b->tiles[b->nt++] = t;
			b->tl[t][b->tn[t]++] = i;
		}
	b->work += (u32)(p->x1 - p->x0 + 1) * (u32)(p->y1 - p->y0 + 1);
	return true;
}

//undoes a prim bin() failed on : its index is the last on every list it reached , the tiles it opened are
//tiles[nt0 ..]
static void unbin(par_batch* b, u32 i, u32 nt0)
{
	const gx_prim* p = &b->p[i];
	for (s32 ty = p->y0 / GX_TILE; ty <= p->y1 / GX_TILE; ty++)
		for (s32 tx = p->x0 / GX_TILE; tx <= p->x1 / GX_TILE; tx++)
		{
			u32 t = (u32)(ty * GX_TILES_X + tx);
			if (b->tn[t] && b->tl[t][b->tn[t] - 1] == i)
				b->tn[t]--;
		}
	b->nt = nt0;
}

//queues the draw's triangles w/ sw_ds0 (its textures resolved or private) , returns how many
static u32 queue(u32 seq, const gx_tri* t, u32 n)
{
	par_batch* b = q_open;
	//the last copy , if its state and images are sw_ds0's (images change only w/ the state or a drop)
	bool cur = b->nst && b->seq == seq && b->ep == tex_epoch();
	for (u32 i = 0; i < n; i++)
	{
		if (b->np >= q_maxp || (!cur && b->nst >= q_maxs))
		{
			rotate();
			b = q_open;
			cur = false;
		}
		if (!cur)
		{
			if (!state_new(b, seq))
				return i;
			cur = true;
		}
		if (b->np == b->cp && !prims_grow(b))
			return i;
		u32 j = b->np;
		if (!sw_prim(&t[i], &b->p[j], &b->f[j]))
			continue;
		b->p[j].st = b->nst - 1;
		u32 nt0 = b->nt;
		if (!bin(b, j))
		{
			unbin(b, j, nt0);
			return i;
		}
		b->np++;
	}
	return n;
}

//a draw w/ a texture the cache doesn't have (above)
static u32 miss(u32 seq, const gx_tri* t, u32 n)
{
	u8 m[20];
	u32 nm = tev_maps(sw_tev, m);
	u64 cost = 0;
	for (u32 i = 0; i < nm; i++)
		cost += tex_miss_cost(sw_tex, m[i]);
	if (!tex_room(cost))
		return 0;
	const sw_pe_t& pe = sw_ds0.pe;
	bool ez = pe.early && pe.zen;
	//nothing reaches the tev : the bounding box may still count (serial)
	u32 skip = pe.bb_cov ? 0 : n;
	if (!pe.tlines || (ez && pe.zfunc == 0))
		return skip;
	if (!ez || pe.zfunc == 7)
	{
		s32 cov = 0;
		for (u32 i = 0; i < n && cov != 1; i++)
		{
			gx_prim p;
			sw_fp f;
			if (!sw_prim(&t[i], &p, &f))
				continue;
			s32 c = sw_prim_covered(&p, pe.tlines);
			if (c)
				cov = c;
		}
		if (!cov)
			return skip;
		if (cov == 1)
		{
			tev_touch(sw_tev, sw_tex);
			return tev_resolve(sw_tev, sw_tex) ? queue(seq, t, n) : 0;
		}
	}
	//alone , w/ its own images (one batch , one state)
	if (n > q_maxp)
		return 0;
	sw_wait();
	for (u32 i = 0; i < nm; i++)
		tex_resolve(sw_tex, m[i]);
	par_batch* b = q_open;
	if (!state_new(b, ~0u))
		return 0;
	tex_ctx* tx = b->tex[b->nst - 1];
	bool ok = true;
	for (u32 i = 0; i < nm && ok; i++)
		ok = tex_private(tx, m[i]);
	u32 k = ok ? queue(~0u, t, n) : 0;
	if (b->nt)
		start(b);
	finish();
	tex_commit(tx);
	sw_wait();
	return k;
}

//sw_ds0 is set up for st (sw_state) ; the triangles not queued are left to the caller (serial , after sw_wait) ,
//all of them when the draw can't be queued
u32 sw_par_draw(const gx_snap* st, const gx_tri* t, u32 n)
{
	sw_fp_setup();
	//serial : the hook / a test sampler see every quad in order , on this thread
	if (sw_shade_hook || !tev_sampler_default(sw_tev))
		return 0;
	//dropped images held past the budget (a tlut load / invalidate per draw , no copy for long) : freed now
	if (!tex_room(tex_held()))
		sw_wait();
	if (!tev_resolve(sw_tev, sw_tex))
		return miss(st->seq, t, n);
	return queue(st->seq, t, n);
}

void sw_par_limits(u32 prims, u32 states)
{
	q_maxp = prims ? prims : PAR_PRIMS;
	q_maxs = states ? states : PAR_STATES;
}

bool sw_par_init(u32 n)
{
	sw_par = false;
	q_open = &q_b[0];
	q_run = 0;
	w_mtx = plat_mutex_create();
	w_go = plat_cond_create();
	w_done = plat_cond_create();
	if (!w_mtx || !w_go || !w_done)
		return false;
	w_stop = false;
	w_gen = w_active = 0;
	w_n = 0;
	if (n > PAR_THR_MAX)
		n = PAR_THR_MAX;
	for (u32 i = 0; i < n; i++)
	{
		w_thr[i] = plat_thread_create(worker, 0);
		if (!w_thr[i])
			break;
		w_n++;
	}
	sw_par = w_n > 0;
	tex_hold(sw_par);
	return sw_par;
}

void sw_par_term()
{
	if (w_mtx)
	{
		sw_wait();
		plat_mutex_lock(w_mtx);
		w_stop = true;
		plat_cond_broadcast(w_go);
		plat_mutex_unlock(w_mtx);
	}
	for (u32 i = 0; i < w_n; i++)
		plat_thread_join(w_thr[i]);
	w_n = 0;
	sw_par = false;
	tex_hold(false);
	tex_release();
	for (u32 k = 0; k < 2; k++)
	{
		par_batch* b = &q_b[k];
		for (u32 i = 0; i < b->nalloc; i++)
		{
			tev_destroy(b->tev[i]);
			tex_destroy(b->tex[i]);
		}
		free(b->st);
		free(b->tev);
		free(b->tex);
		free(b->p);
		free(b->f);
		for (u32 t = 0; t < GX_TILES; t++)
			free(b->tl[t]);
		memset(b, 0, sizeof(*b));
	}
	if (w_done)
		plat_cond_destroy(w_done);
	if (w_go)
		plat_cond_destroy(w_go);
	if (w_mtx)
		plat_mutex_destroy(w_mtx);
	w_done = w_go = 0;
	w_mtx = 0;
}
