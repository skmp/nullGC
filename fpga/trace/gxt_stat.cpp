//gxt_stat trace.gxt [--check] : per frame (xfb copy) counts of a sw renderer trace (--gx-trace) and a
//consistency check of the file (exit 1 on a problem w/ --check)
#include "gxt_read.h"
#include <string.h>
#include <unordered_set>

struct fstat
{
	uint64_t rec[GXT_NTYPES];
	uint64_t sync_k[3], sync_obs, pe_rd, pe_wr;//syncs by raise (GXT_PE_FINISH ..) , syncs the cpu observed
	uint64_t pcov, pfield, pshaded, ptev, pwritten, qshaded;
	uint64_t fetch, fetch_ind, fetch_dep, fetch_none, fetch_tmem, taps;
	uint64_t overwrite_q;//quads of overwrite only draws (gxt_state_overwrite)
	uint64_t clears, xfb, preload_b, tlut_b;
	std::unordered_set<uint32_t> blk;//32 byte ram blocks the taps touched
};

static uint32_t pop4(uint32_t m)
{
	return (m & 1) + (m >> 1 & 1) + (m >> 2 & 1) + (m >> 3 & 1);
}

static void print(const char* name, const fstat& s)
{
	printf("%s : draws %llu states %llu tiles %llu prims %llu quads %llu (shaded %llu , in overwrite-only draws %llu)\n", name,
	       (unsigned long long)s.rec[GXT_DRAW], (unsigned long long)s.rec[GXT_STATE], (unsigned long long)s.rec[GXT_TILE],
	       (unsigned long long)s.rec[GXT_PRIM], (unsigned long long)s.rec[GXT_QUAD], (unsigned long long)s.qshaded,
	       (unsigned long long)s.overwrite_q);
	printf("  px : covered %llu field %llu shaded %llu alpha pass %llu written %llu\n", (unsigned long long)s.pcov,
	       (unsigned long long)s.pfield, (unsigned long long)s.pshaded, (unsigned long long)s.ptev, (unsigned long long)s.pwritten);
	printf("  fetches %llu (ind %llu , dependent %llu , tmem %llu , no texture %llu) taps %llu , ram blocks %zu (%zu KB)\n",
	       (unsigned long long)s.fetch, (unsigned long long)s.fetch_ind, (unsigned long long)s.fetch_dep,
	       (unsigned long long)s.fetch_tmem, (unsigned long long)s.fetch_none, (unsigned long long)s.taps, s.blk.size(),
	       s.blk.size() * 32 / 1024);
	printf("  copies %llu (xfb %llu , clears %llu) preloads %llu (%llu B) tluts %llu (%llu B) invals %llu syncs %llu efb %llu resets %llu\n",
	       (unsigned long long)s.rec[GXT_COPY], (unsigned long long)s.xfb, (unsigned long long)s.clears,
	       (unsigned long long)s.rec[GXT_PRELOAD], (unsigned long long)s.preload_b, (unsigned long long)s.rec[GXT_TLUT],
	       (unsigned long long)s.tlut_b, (unsigned long long)s.rec[GXT_INVAL], (unsigned long long)s.rec[GXT_SYNC],
	       (unsigned long long)s.rec[GXT_EFB], (unsigned long long)s.rec[GXT_RESET]);
	printf("  syncs : draw done %llu , token %llu , token + irq %llu ; observed by the cpu %llu (pe status / token reads %llu , status writes %llu)\n",
	       (unsigned long long)s.sync_k[0], (unsigned long long)s.sync_k[1], (unsigned long long)s.sync_k[2],
	       (unsigned long long)s.sync_obs, (unsigned long long)s.pe_rd, (unsigned long long)s.pe_wr);
}

int main(int argc, char** argv)
{
	const char* path = 0;
	bool check = false;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--check") == 0)
			check = true;
		else
			path = argv[i];
	}
	if (!path)
	{
		printf("usage: gxt_stat trace.gxt [--check]\n");
		return 2;
	}
	gxt_file f;
	if (!gxt_open(&f, path))
	{
		printf("gxt_stat: can't open %s (or not a v%u trace)\n", path, GXT_VERSION);
		return 1;
	}
	printf("trace v%u , efb %ux%u , tile %u\n", f.version, f.efb_w, f.efb_h, f.tile);
	fstat* fr = new fstat();
	fstat* all = new fstat();
	uint64_t cnt[GXT_NTYPES] = {};
	bool sync_open = false;//a sync the cpu has not observed yet (a pe status / token access before the next sync)
	uint64_t errs = 0;
	uint32_t frame = 0, want_fetch = 0;
	bool have_state = false, ended = false, end_ok = false;
	gxt_state st;
	gxt_quad q = {};
	gxt_rec r;
#define BAD(...)                         \
	do                                   \
	{                                    \
		if (errs++ < 10)                 \
			printf("check: " __VA_ARGS__); \
	} while (0)
	while (gxt_next(&f, &r))
	{
		if (ended)
			BAD("records after the end record\n");
		if (r.type < GXT_NTYPES)
			cnt[r.type]++;
		if (r.type != GXT_FETCH && want_fetch)
		{
			BAD("quad (%u , %u) : %u fetches missing\n", q.x, q.y, want_fetch);
			want_fetch = 0;
		}
		for (fstat* s : { fr, all })
		{
			if (r.type < GXT_NTYPES)
				s->rec[r.type]++;
		}
		switch (r.type)
		{
		case GXT_STATE:
			if (!gxt_state_dec(&r, &st))
				BAD("bad state record\n");
			have_state = true;
			break;
		case GXT_DRAW: {
			gxt_draw d;
			if (!gxt_draw_dec(&r, &d) || !have_state || d.state != st.id)
				BAD("draw w/o its state\n");
			break;
		}
		case GXT_QUAD:
			gxt_quad_dec(&r, &q);
			if ((q.field & ~q.cov) || (q.shaded & ~q.field) || (q.tev & ~q.shaded) || (q.written & ~q.tev))
				BAD("quad (%u , %u) masks not nested\n", q.x, q.y);
			want_fetch = q.nfetch;
			for (fstat* s : { fr, all })
			{
				s->pcov += pop4(q.cov);
				s->pfield += pop4(q.field);
				s->pshaded += pop4(q.shaded);
				s->ptev += pop4(q.tev);
				s->pwritten += pop4(q.written);
				s->qshaded += q.shaded != 0;
				s->overwrite_q += have_state && gxt_state_overwrite(&st);
			}
			break;
		case GXT_FETCH: {
			gxt_fetch fe;
			if (!want_fetch)
				BAD("fetch w/o a quad\n");
			else
				want_fetch--;
			if (!gxt_fetch_dec(&r, &fe))
				BAD("fetch : %u taps , mask %x flags %x\n", fe.n, fe.mask, fe.flags);
			if (have_state && (fe.slot >= st.nslot || st.slot[fe.slot].map != fe.map || st.slot[fe.slot].ind != !!(fe.flags & GXT_F_IND)))
				BAD("fetch slot %u not in the state's plan\n", fe.slot);
			//an indirect stage samples the quad's unshaded pixels too
			if (fe.mask != (fe.flags & GXT_F_IND ? 15 : q.shaded))
				BAD("fetch mask %x , shaded %x\n", fe.mask, q.shaded);
			for (fstat* s : { fr, all })
			{
				s->fetch++;
				s->fetch_ind += (fe.flags & GXT_F_IND) != 0;
				s->fetch_dep += (fe.flags & GXT_F_DEP) != 0;
				s->fetch_none += (fe.flags & GXT_F_NONE) != 0;
				s->fetch_tmem += (fe.flags & GXT_F_TMEM) != 0;
				s->taps += fe.n;
				if (!(fe.flags & GXT_F_TMEM))
					for (uint32_t i = 0; i < fe.n; i++)
					{
						s->blk.insert(fe.a[i] >> 5);
						if (fe.fmt == 6)
							s->blk.insert((fe.a[i] >> 5) + 1);
					}
			}
			break;
		}
		case GXT_COPY: {
			gxt_copy c;
			gxt_copy_dec(&r, &c);
			for (fstat* s : { fr, all })
			{
				s->clears += c.clear;
				s->xfb += c.xfb;
			}
			if (c.xfb)
			{
				char n[32];
				snprintf(n, sizeof(n), "frame %u", c.frame);
				print(n, *fr);
				delete fr;
				fr = new fstat();
				frame++;
			}
			break;
		}
		case GXT_SYNC:
			sync_open = true;
			break;
		case GXT_PE: {
			if (r.n < 2 || r.w[0] > GXT_PE_WR_ISR)
			{
				BAD("bad pe record\n");
				break;
			}
			bool cpu = r.w[0] >= GXT_PE_RD;
			for (fstat* s : { fr, all })
			{
				if (!cpu)
					s->sync_k[r.w[0]]++;
				s->pe_rd += r.w[0] == GXT_PE_RD;
				s->pe_wr += r.w[0] == GXT_PE_WR_ISR;
				s->sync_obs += cpu && sync_open;
			}
			if (cpu)
				sync_open = false;
			break;
		}
		case GXT_PRELOAD: {
			gxt_preload p;
			gxt_preload_dec(&r, &p);
			fr->preload_b += p.bytes;
			all->preload_b += p.bytes;
			break;
		}
		case GXT_TLUT: {
			gxt_tlut t;
			gxt_tlut_dec(&r, &t);
			fr->tlut_b += t.bytes;
			all->tlut_b += t.bytes;
			break;
		}
		case GXT_END: {
			gxt_end e;
			ended = true;
			if (!gxt_end_dec(&r, &e))
			{
				BAD("bad end record\n");
				break;
			}
			end_ok = e.taps == all->taps;
			for (uint32_t i = 1; i < GXT_NTYPES; i++)
				if (i != GXT_END && e.cnt[i] != cnt[i])
				{
					BAD("end : %s %u records , read %llu\n", gxt_type_name(i), e.cnt[i], (unsigned long long)cnt[i]);
					end_ok = false;
				}
			break;
		}
		}
	}
	if (f.err)
		BAD("truncated record\n");
	if (!ended)
		BAD("no end record (emulator killed ?)\n");
	else if (!end_ok)
		BAD("end totals differ\n");
	if (fr->rec[GXT_DRAW] || fr->rec[GXT_COPY])
		print("tail", *fr);
	print("total", *all);
	printf("frames %u , check : %llu problems\n", frame, (unsigned long long)errs);
	gxt_close(&f);
	delete fr;
	delete all;
	return check && errs ? 1 : 0;
}
