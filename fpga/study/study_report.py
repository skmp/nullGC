#!/usr/bin/env python3
# study_report.py all.csv : the markdown tables of docs/fpga/TEXTURE_STUDY.md from run_study.sh's results
import csv
import sys

ORDER = ["240p_menu", "swiss", "3D_CubedTileDemo", "3D_Light1", "3D_Light1_ab", "3D_Light2", "3D_Light3", "3D_Light3_a",
         "3D_Light4", "3D_sample1", "3D_sample2", "3D_sample3", "3D_sample4", "3D_sample5", "unlimited3d", "cube_tex", "fbo",
         "gl2gears"]
SHORT = {"3D_CubedTileDemo": "CubedTile", "unlimited3d": "unlim3d", "240p_menu": "240p"}

COLS = ("prog,cfg,frames,mcyc,fps,stall_pct,dep_pct,front_pct,fb_pct,isp_pct,copy_pct,px,grp,grp_dep,lines,hit_pct,miss,pf,"
        "pf_used,flushes,windows,tile_visits,dd_tex_kb,sd_tex_kb,dd_fb_kb,sd_fb_kb,dd_copy_kb,fb_copy_rd_kb,fb_ld_c_kb,"
        "fb_ld_z_kb,fb_st_c_kb,fb_st_z_kb,fb_st_used_kb,dd_util_pct,sd_util_pct,pre_kb,dd_list_kb,dd_prim_kb,dd_state_kb,"
        "syncs,syncs_obs,sy_finish,sy_token,sy_token_int").split(",")
CCOLS = "prog,cache,line,kb,ways,lines,miss,hit_pct,miss_kb,compulsory_kb".split(",")

runs = {}
cache = {}
for row in csv.reader(open(sys.argv[1])):
    if not row:
        continue
    if row[1] == "cache":
        d = dict(zip(CCOLS, row))
        cache[(d["prog"], int(d["line"]), int(d["kb"]), int(d["ways"]))] = {k: float(v) for k, v in d.items() if k not in ("prog", "cache")}
        continue
    d = dict(zip(COLS, row))
    runs[(d["prog"], d["cfg"])] = {k: (float(v) if k not in ("prog", "cfg") else v) for k, v in d.items()}

progs = [p for p in ORDER if (p, "t_ideal") in runs] + sorted({p for p, _ in runs} - set(ORDER))


def nm(p):
    return SHORT.get(p, p)


def g(p, c, k):
    return runs[(p, c)][k]


def slow(p, c, ref):
    return 100 * (g(p, c, "mcyc") / g(p, ref, "mcyc") - 1)


def table(head, rows):
    print("| " + " | ".join(head) + " |")
    print("|" + "|".join("---" if i == 0 else "---:" for i in range(len(head))) + "|")
    for r in rows:
        print("| " + " | ".join(r) + " |")
    print()


def f0(x):
    return "%.0f" % x


def f1(x):
    return "%.1f" % x


def mbs(kb):
    # KB a frame -> MB/s at 60 frames a second
    return kb * 1024 * 60 / 1e6


# 1 : the programs
print("### Table 1: the workload (per frame, averages of 5 frames after 1 warm-up frame)\n")
rows = []
for p in progs:
    r = runs[(p, "t_ideal")]
    comp = cache.get((p, 32, 256, 8), {}).get("compulsory_kb", 0)
    rows.append([nm(p), f0(r["px"]), f0(r["grp"]), f0(r["grp_dep"]), f1(r["grp"] / max(r["px"], 1)), f0(r["lines"]),
                 f0(comp), f1(r["windows"]), f0(r["tile_visits"]), "%.2f" % r["mcyc"], f0(r["fps"]), f1(r["isp_pct"])])
table(["program", "pixels shaded", "texture groups", "dependent", "groups/px", "32 B line accesses", "distinct lines KB",
       "windows", "tile visits", "Mclk ideal", "fps ideal", "tsp waits for isp %"], rows)

# 2 : texturing alone
TEX = ["t_noq_dd", "t_polly2_dd", "t_walk_dd", "t_hum_dd", "t_hum64_dd", "t_hum_dd_busy50", "t_hum_dd_l320", "t_polly2_sd100",
       "t_hum_sd100", "t_hum_sd133", "t_hum_sd167"]
print("### Table 2: texturing alone, slowdown in % over no texture misses (t_ideal)\n")
rows = []
tot = {c: 0.0 for c in TEX}
tot_i = 0.0
for p in progs:
    rows.append([nm(p)] + [f1(slow(p, c, "t_ideal")) for c in TEX])
    for c in TEX:
        tot[c] += g(p, c, "mcyc")
    tot_i += g(p, "t_ideal", "mcyc")
rows.append(["**all (sum of clocks)**"] + ["**%.1f**" % (100 * (tot[c] / tot_i - 1)) for c in TEX])
rows.append(["**worst**"] + ["**%.1f**" % max(slow(p, c, "t_ideal") for p in progs) for c in TEX])
table(["program"] + [c[2:] for c in TEX], rows)

print("### Table 3: texture fill traffic (32 KB direct mapped, 32 B lines, hit under miss)\n")
rows = []
for p in progs:
    r = runs[(p, "t_hum_dd")]
    rows.append([nm(p), "%.2f" % r["hit_pct"], f0(r["miss"]), f1(r["dd_tex_kb"]), f1(mbs(r["dd_tex_kb"])),
                 f1(r["dd_util_pct"]), f1(runs[(p, "t_hum_sd133")]["sd_util_pct"])])
table(["program", "line hit %", "fills/frame", "KB/frame", "MB/s at 60 fps", "ddr3 port busy %", "sdram 133 busy %"], rows)

print("### Table 3b: the command stream next to the texture fills: ddr3 KB per frame (s_hyp: textures in ddr3, fb in sdram)\n")
rows = []
tt = [0.0] * 5
for p in progs:
    r = runs[(p, "s_hyp")]
    cmd = r["dd_list_kb"] + r["dd_prim_kb"] + r["dd_state_kb"]
    v = [r["dd_tex_kb"], r["dd_list_kb"], r["dd_prim_kb"], r["dd_state_kb"], cmd]
    tt = [a + b for a, b in zip(tt, v)]
    rows.append([nm(p)] + [f0(x) for x in v] + [f1(r["dd_util_pct"]), f1(runs[(p, "s_hyp_nocmd")]["dd_util_pct"]),
                                                f1(100 * (g(p, "s_hyp", "mcyc") / g(p, "s_hyp_nocmd", "mcyc") - 1))])
rows.append(["**all**"] + ["**%.0f**" % x for x in tt] + ["", "", ""])
table(["program", "texture fills", "tile lists", "prim records", "states (upper bound)", "commands total", "ddr3 busy %",
       "ddr3 busy % w/o commands", "clocks vs w/o commands %"], rows)

# 4 : cache sweep
print("### Table 4: cache size, line and ways: line hit % (all programs' accesses together) and fill KB per frame (sum over programs)\n")
sizes = [2, 4, 8, 16, 32, 64, 128, 256]
rows = []
for line in (32, 64, 128):
    for ways in (1, 2, 4):
        hits = []
        for kb in sizes:
            a = sum(cache[(p, line, kb, ways)]["lines"] for p in progs if (p, line, kb, ways) in cache)
            m = sum(cache[(p, line, kb, ways)]["miss"] for p in progs if (p, line, kb, ways) in cache)
            mk = sum(cache[(p, line, kb, ways)]["miss_kb"] for p in progs if (p, line, kb, ways) in cache)
            hits.append("%.2f / %.0f" % (100 * (1 - m / a) if a else 100, mk))
        rows.append(["%d B, %d way" % (line, ways)] + hits)
table(["line, ways"] + ["%d KB" % k for k in sizes], rows)
comp = sum(cache[(p, 32, 256, 8)]["compulsory_kb"] for p in progs if (p, 32, 256, 8) in cache)
print("Compulsory (distinct 32 B lines since the last invalidate, summed over programs): %.0f KB per frame.\n" % comp)

print("### Table 5: per program line hit % vs cache size (32 B lines, direct mapped / 2 way)\n")
rows = []
for p in progs:
    rows.append([nm(p)] + ["%.1f/%.1f" % (cache[(p, 32, kb, 1)]["hit_pct"], cache[(p, 32, kb, 2)]["hit_pct"]) for kb in sizes])
table(["program"] + ["%d KB" % k for k in sizes], rows)

# 6 : latency x lookahead
print("### Table 6: ddr3 latency x lookahead (hit under miss, texturing alone): slowdown % over t_ideal, all programs (sum of clocks) / worst program\n")
lats = [80, 160, 320, 640]
looks = [0, 8, 16, 32, 64, 128, 256]
rows = []
for l in lats:
    r = ["%d ns (%d clk) + spread" % (l, l / 10)]
    for k in looks:
        c = "l%d_k%d" % (l, k)
        if (progs[0], c) not in runs:
            r.append("")
            continue
        s = 100 * (sum(g(p, c, "mcyc") for p in progs) / tot_i - 1)
        w = max(slow(p, c, "t_ideal") for p in progs)
        wp = max(progs, key=lambda p: slow(p, c, "t_ideal"))
        r.append("%.1f / %.1f (%s)" % (s, w, nm(wp)))
    rows.append(r)
table(["latency"] + ["look %d" % k for k in looks], rows)

# 7 : system
SYS = ["s_v01", "s_hyp", "s_hyp_sd133", "s_sd100", "s_sd133", "s_sd167", "s_v01_dd", "s_dd", "s_texsd133_fbdd", "s_hyp_texideal",
       "s_hyp_nocmd", "s_dd_nocmd"]
print("### Table 7: textures + frame buffer, syncs end windows: engine frames per second (100 MHz, 1 px/clk)\n")
rows = []
for p in progs:
    rows.append([nm(p)] + [f0(g(p, c, "fps")) for c in SYS])
table(["program"] + [c[2:] for c in SYS], rows)
print("### Table 8: the same, sdram data bus busy % / ddr3 port busy %\n")
rows = []
for p in progs:
    rows.append([nm(p)] + ["%.0f/%.0f" % (g(p, c, "sd_util_pct"), g(p, c, "dd_util_pct")) for c in SYS])
table(["program"] + [c[2:] for c in SYS], rows)
LZ = ["s_hyp_obs", "s_dd_obs", "s_hyp_lazy", "s_sd133_lazy", "s_dd_lazy", "s_hyp_lazy_texideal"]
print("### Table 9: syncs per frame, and windows that end only at observed syncs (obs) or at no sync (lazy, a bound): engine fps (sdram busy %)\n")
rows = []
for p in progs:
    r = runs[(p, "s_hyp")]
    rows.append([nm(p), "%.1f / %.1f / %.1f" % (r["sy_finish"], r["sy_token"], r["sy_token_int"]), f1(r["syncs_obs"])] +
                ["%.0f (%.0f%%)" % (g(p, c, "fps"), g(p, c, "sd_util_pct")) for c in LZ])
table(["program", "syncs: draw done / token / token+irq", "observed"] + [c[2:] for c in LZ], rows)

# 10 : fb policies
FB = ["fb_naive", "fb_skip", "fb_skipcov", "fb_fused", "fb_fused_dirty", "fb_fused_bpp3", "fb_strict", "fb_obs", "fb_lazy",
      "fb_naive_lazy"]
print("### Table 10: frame buffer + copy traffic in sdram (KB per frame: loads + stores + copy reads), sdram 100 MHz\n")
rows = []
for p in progs:
    rows.append([nm(p)] + [f0(g(p, c, "sd_fb_kb")) for c in FB])
table(["program"] + [c[3:] for c in FB], rows)
print("### Table 11: the fused policy in detail (KB per frame), and the stores read back later (oracle)\n")
rows = []
for p in progs:
    r = runs[(p, "fb_fused")]
    rows.append([nm(p), f1(r["windows"]), f0(r["tile_visits"]), f0(r["fb_ld_c_kb"]), f0(r["fb_ld_z_kb"]), f0(r["fb_st_c_kb"]),
                 f0(r["fb_st_z_kb"]), f0(r["fb_copy_rd_kb"]), f0(r["fb_st_used_kb"]), f0(r["dd_copy_kb"]),
                 f1(mbs(r["sd_fb_kb"])), f0(r["fps"])])
table(["program", "windows", "tile visits", "load c", "load z", "store c", "store z", "copy read", "stores read later",
       "copy write (ddr3)", "sdram MB/s at 60", "fps"], rows)

# 12 : indirect
print("### Table 12: indirect texturing: slowdown % over the same run w/ dependent addresses known early (dep_ign)\n")
rows = []
for p in progs:
    r = [nm(p), f0(g(p, "y_dd", "grp_dep"))]
    for a, b in (("i_dd", "i_dd_ign"), ("i_dd_p2", "i_dd_p2_ign"), ("y_dd", "y_dd_ign"), ("y_dd_l320", "y_dd_l320_ign"),
                 ("y_sd133", "y_sd133_ign")):
        r.append(f1(100 * (g(p, a, "mcyc") / g(p, b, "mcyc") - 1)))
    r.append(f1(slow(p, "y_dd", "y_ideal")))
    r.append(f1(slow(p, "y_dd", "t_ideal")))
    rows.append(r)
table(["program", "dep groups (synthetic)", "real, ddr3", "real, ddr3 polly2", "synthetic, ddr3", "synthetic, ddr3 320 ns",
       "synthetic, sdram 133", "synthetic vs its ideal", "synthetic vs no indirect"], rows)

print("### Table 12b: the dependent address latency (dep_lat clocks from the indirect texel to the dependent address; ddr3 160 ns): slowdown % over dep_ign\n")
rows = []
for p in progs:
    r = [nm(p)]
    for a in ("i_dd", "i_dd_dl12", "i_dd_dl24", "i_dd_dl40", "y_dd", "y_dd_dl12", "y_dd_dl24", "y_dd_dl40"):
        r.append(f1(100 * (g(p, a, "mcyc") / g(p, a[0] + "_dd_ign", "mcyc") - 1)))
    r.append(f1(g(p, "i_dd_dl40", "dep_pct")))
    rows.append(r)
table(["program", "real 4", "real 12", "real 24", "real 40", "synthetic 4", "synthetic 12", "synthetic 24", "synthetic 40",
       "real 40: dep wait %"], rows)

# 13 : misc
MISC = ["m_hsr0", "m_batch16", "m_batch256", "m_serp", "m_zorder", "m_tev16", "m_kb8", "m_kb16", "m_kb64", "m_kb16_w2",
        "m_line64", "m_hits2", "m_clk133"]
print("### Table 13: other parameters, clocks relative to m_base (hit under miss, ddr3 160 ns), % (negative is faster)\n")
rows = []
for p in progs:
    rows.append([nm(p)] + [f1(100 * (g(p, c, "mcyc") / g(p, "m_base", "mcyc") - 1)) for c in MISC])
tb = sum(g(p, "m_base", "mcyc") for p in progs)
rows.append(["**all**"] + ["**%.1f**" % (100 * (sum(g(p, c, "mcyc") for p in progs) / tb - 1)) for c in MISC])
table(["program"] + [c[2:] for c in MISC], rows)
print("m_clk133 is in engine clocks at 133 MHz: its time per frame is (1 + x/100) * 100/133 of m_base's.\n")
