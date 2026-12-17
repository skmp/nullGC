# Texture and frame buffer traffic study for clipper-rtl-lite

This study replays what the software renderer drew for every homebrew frame-CRC program through a model of the planned FPGA tile engine. It asks five questions the owner set (`fpga_prep` spec, 2026-12-15):

1. Is SDRAM bandwidth or DDR3 latency the bigger problem for textures?
2. Where should textures be read from (texture source placement, "TC in SDRAM" or not)?
3. What size, line and associativity should the texture cache have?
4. What queue depth, lookahead and reordering does the polly2-style texture queue need?
5. How much frame buffer (FB) tile traffic is there, and which policies keep it down?

Everything here comes from a model, not from hardware. Section 6 lists what the model leaves out. The DDR3 latency in particular has never been measured on a DE10-Nano (`docs/fpga/BOARD.md` 6.3), so every DDR3 result is shown over a range of latencies.

## 1. Answers and recommendation

All numbers are for a 100 MHz engine that shades one pixel a clock (section 3). "Slowdown" is the extra engine time over the same run with no texture misses.

**1. Textures: SDRAM bandwidth hurts more than DDR3 latency, once the queue is right.** With the textures alone (no FB traffic, Table 2):

| texture source | slowdown, all programs | 3D_sample3 (texture heavy) |
|---|---:|---:|
| DDR3, 160 ns + spread, hit-under-miss queue of 32 | 19% | 120% |
| DDR3, same, queue of 64 | 8% | 53% |
| DDR3, 320 ns, queue of 32 | 42% | 248% |
| SDRAM 100 MHz, queue of 32 | 43% | 268% |
| SDRAM 133 MHz | 29% | 192% |
| SDRAM 167 MHz | 21% | 144% |

A 64-bit DDR3 port at 160 ns with a 64-deep queue is better than SDRAM at any clock, even before SDRAM has to carry FB tiles too. SDRAM is slower for textures because one 32-byte line takes 16 data clocks on its 16-bit bus. DDR3 delivers the same line in 4, and its latency can be hidden by having many lines in flight. When FB tiles share the SDRAM, the gap gets larger (Table 7: 3D_sample2 drops from 251 to 142 fps, 3D_sample3 from 75 to 69, CubedTile from 71 to 46). So the owner is right that SDRAM bandwidth is the bigger problem, and the data says it is a problem for the FB as well (point 5).

Homebrew texture traffic is small. The median program fetches 28 KB per frame and the heaviest 1.7 MB (fbo, 107 MB/s at 60 fps; Table 3). On a 100 MHz engine, the 64-bit DDR3 port is less than 51% busy with texture fills in every program.

The texture fills are not the only DDR3 traffic. The engine also reads its command stream over the same port: tile lists, prim records (re-read for every tile a prim touches) and state records (Table 3b, section 3.3). Summed over the programs that is 15.4 MB a frame against 5.7 MB of texture fills. In the grrlib lighting demos (5,000-11,000 small triangles a frame) the prim records are 0.7-2.0 MB a frame against 12-32 KB of texture fills, and they raise the port's busy share from 13-23% to 31-73%. 3D_sample3's states (2.9 MB a frame, an upper bound: section 6) make it 37% slower. The DDR3 port has headroom for textures, but much less than the texture fills alone suggest.

**2. Placement: read textures straight from guest RAM in DDR3**, through a block RAM cache fed by the queue's prefetcher. Do not copy textures into SDRAM. This was the working hypothesis, and the data supports it. A copy in SDRAM would also need upload traffic, and it would need coherence with EFB-to-texture copies, which this model does not even charge for (section 6).

**3. Cache: 32 KB, direct mapped, 64-byte lines** (two GX blocks: a whole RGBA8 block, or two neighbouring 32-byte blocks). If block RAM is tight, use **16 KB, 2-way, 64-byte lines**.

- 32-byte lines cost 9% more engine time than 64-byte lines overall, and up to 36% more (CubedTile; 3D_sample3 30%; Table 13), because one 64-byte fill fetches a neighbour the walker would otherwise have to find and issue.
- 128-byte lines raise the hit rate further (Table 4), but they waste bandwidth on minified textures.
- Above 16 KB, the hit rate is flat in aggregate: 97.7% at 16 KB and 98.1% at 256 KB with 32-byte lines (Table 4). But not every remaining miss is compulsory (a line's first use since the last invalidate or since an EFB copy overwrote it): at 32 KB direct mapped, 5698 KB a frame of fills against 4500 KB compulsory (21% capacity and conflict misses), and still 4944 KB at 256 KB.
- The capacity misses sit in the programs that look most like commercial games: 3D_sample2 (a large minified texture without mipmaps: 59.8% hits at 32 KB, 77.6% at 256 KB, 877 KB of fills against 369 KB compulsory), CubedTile (1459 KB against 1258), fbo (render-to-texture: 1738 KB against 1456) and 3D_sample3 (830 KB against 672). For games with more render-to-texture and minified textures, size the cache above 32 KB if block RAM allows.
- Below 8 KB, direct mapped breaks down (cube_tex, 3D_sample3; Table 5), and 2-way fixes it.
- Associativity hardly matters at 16 KB and above.

**4. Queue: keep polly2's request queue, but run the walker all the time, add hit-under-miss, and make it 64 deep.** From polly2 `main` to the recommendation (Table 2, all programs, DDR3 160 ns):

| queue | slowdown |
|---|---:|
| no queue (one miss at a time) | 71% |
| polly2 `main`: 32 deep, in order, walker only while the head waits | 48% |
| + the walker probes all the time | 22% |
| + hit-under-miss (serve any ready entry; results reordered back) | 19% |
| + 64 deep, 64 lookahead, 8 prefetches in flight | 8% |

- polly2's walker runs only while the cache is frozen on a miss. On streaming access (a render-to-texture sampled once, as in fbo, or minified textures) the queue drains at the hit rate and the walker sees too few entries ahead. Running it continuously is the largest single gain.
- The lookahead needed is about 4 queue entries per clock of DDR3 latency (Table 6):
  - 16 clocks (160 ns): 64 entries give 8%;
  - 32 clocks (320 ns): 128 entries give 9.5%;
  - 64 clocks (640 ns): even 256 entries leave 17%.
- Polly2's old serial prefetcher managed one line per ~23 cycles in simulation, against a simulated DDR model (8-23 clocks of latency), not a measurement. Size the queue for 64 entries and 8 to 16 lines in flight, and grow it to 128 if the board measurement (BOARD.md 8.2) shows more than 250 ns.
- Two groups served a clock (`hits2`) gains 6% overall and 16% on swiss, which samples 2.4 textures a pixel. It needs a 2-pixel TSP and a second cache read port.

**5. FB tiles: with every sync ending a window, the SDRAM is the engine's bottleneck, not the textures.** In the hypothesis configuration (textures in DDR3, FB tiles in 16-bit SDRAM at 100 MHz), the SDRAM data bus is 78-99% busy in 15 of 18 programs (Table 8). The engine reaches only 22-57 fps in 240p, swiss, cube_tex, fbo and gl2gears (Table 7). Swiss is limited by its TSP work (1.8 Mclk a frame), not by memory. Making the texture fetches free (`hyp_texideal`) changes almost nothing outside 3D_sample2 and 3D_sample3, so the FB traffic causes this.

`hyp` is COMMANDS.md v0.1 plus three policies v0.1 does not have: no load of a tile whose first draw in the window covers it (v0.1 loads every tile a segment touches, 9.3), the copy fused into the window end, and no store of tiles the copy then clears (15.6). The `v01` column is v0.1 as specified (`fuse=0,cover=0`, every sync a blocking fence). It is the same as `hyp` in 240p and most grrlib demos, and up to 40% slower elsewhere: fbo 13 against 22 fps, cube_tex 32 against 53, swiss 39 against 54, gl2gears 17 against 22, CubedTile 56 against 71, unlimited3d 74 against 91.

The traffic comes from barriers, not from pixels:

- 240p ends its window 114 times a frame and gl2gears 130 times, because there is a sync between draws (draw-done or token).
- Each window loads and stores every tile it touches.
- A sync just before the XFB copy (cube_tex, all grrlib demos) stops the copy from being fused with the last tiles. Every tile is then stored and read back by the copy.

What helps (Tables 10 and 11):

- **Skip the load of a cleared tile**, and of a tile whose first draw overwrites it all (cube_tex and fbo clear with a draw, not with a copy). These two cut 20-90% of the naive traffic. They are required.
- **Copy from the tile buffer at the window end, and do not store tiles that the copy then clears.** This removes all FB traffic in swiss.
- **Ending windows only at the syncs the CPU observes does not help: in these programs it observes every one.** The trace records, for every sync, whether it was a draw-done, a token or a token with interrupt, and whether the CPU then read PE_ISR or PE_TOKEN, or wrote PE_ISR, before the next sync (Table 9). Every draw-done is followed by the finish interrupt's handler (GX_DrawDone waits on it), and every token pair by the token interrupt's handler, which reads the token register. So `obs` (end a window only at an observed sync) gives the same windows and fps as `hyp` in every program.
  - Without syncs as window ends (`lazy`, windows end only at copies, peek/poke and resets), most demos need no SDRAM FB traffic at all, and 240p goes from 57 to 323 fps, gl2gears from 22 to 80 (Table 9). That is a bound, not a design: the CPU is waiting on those syncs.
  - Reaching it needs a backend contract change, not just a policy: the ARM would acknowledge draw-done and tokens as soon as it has binned them (before the tiles are rendered), which COMMANDS.md 7.6 does not allow (every sync is a blocking FENCE; an asynchronous fence is "not in v0.1", 15.5).
  - An early acknowledgement also removes the guarantee that COMMANDS.md 7.5 relies on for hoisted TEX_INVAL ("a sync point is a FENCE barrier"): once the CPU sees the sync, it may overwrite texture memory that the unrendered window still samples. The contract change therefore also needs texture-write ordering, for example the ARM holding back or copying CPU writes to texture ranges the open windows read. This is not designed or modelled.
- Packed 24-bit storage saves 25% (`fused_bpp3`). Storing only the 32-byte chunks that were written saves 0-20%.
- Programs that copy without clearing (cube_tex, fbo, gl2gears, CubedTile) still store colour and Z every frame. Z is never read back in cube_tex, CubedTile or the grrlib demos (Table 11: "stores read later" equals the colour store). If the next window's first draw covers the tile, the store was wasted. Deferring the store decision until the ARM has seen the next window's first draw would save it. That is not modelled.

Even with all of these, fbo (render-to-texture: three copies a frame) needs 6.2 MB a frame of SDRAM traffic (lazy). That is 380 MB/s at 60 fps, more than the bus has. gl2gears and cube_tex need 2.4 MB (147 MB/s). With the FB in DDR3 on the same 64-bit port, every program except swiss (which is TSP-bound) runs 1.2-4.1x faster than with the FB in SDRAM (Table 7, `dd`). That port is then 77-115% busy with read plus write data, which are separate paths on f2sdram, and the command stream is part of that: without it (`dd_nocmd`) the grrlib lighting demos would run 13-73% faster again (3D_Light1 435 against 261 fps) and 3D_sample3 88% faster. The port is also shared with the ARM cores and the scaler, which the `busy50` row shows is a real risk.

**Cross-check with the C model (MODEL.md section 5).** The C model implements v0.1, so compare it with `v01`, not `hyp`:

- cube_tex 41.0 ms a frame against 31.2 ms here, gl2gears 77.6 against 58.1, fbo 108.3 against 75.2. The C model charges SDRAM at a flat 1.5 bytes a clock; this study's SDRAM model gives about 1.97 for 256-byte bursts at 100 MHz (section 3.3, idealised: section 6). That ratio, 1.31, accounts for most of the gap (31.2 x 1.31 = 41 ms). The bytes agree: cube_tex 6.15 MB a frame there, 6.0 MB here.
- 240p 18.6 against 17.5 ms and Swiss 28.7 against 25.4 ms: closer than the SDRAM ratio. v0.1 also loads z for every tile it touches, where this study loads z only when a draw in the window tests it.
- The grrlib demos differ more: 3D_Light1 moves 2.21 MB of SDRAM a frame in the C model and 1.02 MB here (14.8 against 5.7 ms). This is not reconciled; the likely causes are the same z-load rule and the per-segment tile handling, but it has not been traced.
- `hyp`'s much lower traffic (cube_tex 3.6 MB, Swiss none) comes from the three policies above, not from a disagreement between the models.
- The study averages 5 frames after a warm-up frame, the C model 2 frames.

**Recommendation for the PoC:**

1. Textures read from guest RAM in DDR3, on the core's 64-bit port.
   - 32 KB direct-mapped (or 16 KB 2-way) BRAM cache, 64-byte lines.
   - polly2's request queue, extended to 64 entries with a walker that always runs, hit-under-miss, and 8 lines in flight.
   - Dependent (indirect) fetches on their own port, as polly2 did for VQ (point 6 below).
2. FB tiles in SDRAM, with load skipped on clear and on full overwrite, the copy fused into the window end, and no store of tiles the copy clears. The last three are changes to v0.1 (COMMANDS.md 9.3, 15.6); without them (`v01`) cube_tex, fbo and swiss lose 28-40% of their fps (Table 7).
3. Early sync acknowledgement needs a backend contract change: an early draw-done/token acknowledgement plus texture-write ordering (see point 5). Without it, every sync in these programs is observed and ends a window, and the SDRAM FB cannot reach 60 fps on 5 of the 18 programs (240p, swiss, cube_tex, fbo, gl2gears). Decide whether to design that change before committing to the FB in SDRAM; do not count on its gains until then.
4. Keep an "FB in DDR3" build option. Decide between it and SDRAM after the board measurements in BOARD.md section 8, using DDR3 latency under ARM and scaler load, and count the command stream on the same port (Table 3b). If DDR3 holds at 160-250 ns with the ARM busy, the FB belongs in DDR3 too and the SDRAM can hold FB tiles for render-to-texture only. If DDR3 degrades badly under load, keep the FB in SDRAM; it then needs the contract change of point 3 to reach 60 fps in the sync-heavy programs.
5. Reduce the command stream before it competes with textures: more state slots or a smaller state record (MODEL.md finding 6), and fewer per-tile prim re-reads for large prims (COMMANDS.md 15.8).

**6. Indirect texturing costs little latency once dependent fetches have their own port.**

- In this model the indirect-stage samples are served by a separate in-order port ahead of the direct samples, as polly2 did for its VQ codebook. A dependent fetch can issue `dep_lat` clocks after its indirect texel is served: 4 by default, which is optimistic for decode, the indirect matrix and address generation.
- Swiss is the only program that uses indirect texturing: 614,400 dependent groups a frame. Honouring the dependency costs it 0.2% at 4 clocks, because its maps fit in the cache. The penalty grows with the indirect pipeline depth (Table 12b): 0.6% at 12 clocks, 1.2% at 24, and 13.8% at 40 (a quarter of its clocks then wait for a dependent address).
- A synthetic test gives every textured pixel a bump-map fetch first, from a 128x128 I8 map, one texel per 2x2 screen pixels, bilinear. That makes all its direct fetches dependent. Over the same run with dependent addresses known early:
  - 0-14% at 160 ns;
  - up to 25% at 320 ns (unlimited3d);
  - SDRAM 133 behaves the same (Table 12).
  - The synthetic test is far more sensitive to `dep_lat` than real Swiss (Table 12b): at 12 clocks swiss's synthetic run is 105% slower than with early addresses, the others 0.5-23%; at 40 clocks 3-445%.
- So the indirect-to-address path must be short: real Swiss tolerates about 24 clocks, a game that bump-maps every pixel does not tolerate even 12 without more pixels in flight.
- The larger cost is the extra fetch itself: the extra group a pixel doubles the TSP's texture work ("vs no indirect", about +100%). An FPGA that has to run indirect-heavy games at speed needs 2 groups a clock (`hits2`).

## 2. What was run

Programs: every homebrew frame-CRC ctest in `CMakeLists.txt` (`hb_*`): `240p_menu`, `swiss`, the 14 3D demos (11 grrlib, 3 opengx) and the two input variants `3D_Light1_ab` and `3D_Light3_a`. That makes 18 runs.

- Each program runs with its ctest arguments (`--gx-inline --rtc 0 --frames N`, plus `--input` for the two variants). `--gx-trace` records six frames (XFB copies) ending at or near the checked fields (`fpga/study/programs.txt`).
- The model treats the first frame as warm-up for the caches and tile states. The tables are averages over the other five.
- swiss and 240p make fewer XFB copies than fields (swiss 79 in 128 fields; 240p about one a field). Their windows were chosen by counting copies.

Homebrew is light. One or two textures a pixel, small textures, a few draws a frame, and almost no indirect texturing. Treat every result as a lower bound for commercial games. Most draws are not "overwrite only" either: the grrlib demos leave the alpha test able to kill, and some draw with z after texturing. Only cube_tex (20% of its quads) and gl2gears (14%) have draws where hidden-surface removal before shading could apply. HSR saved 16% of cube_tex's time and nothing elsewhere (`hsr0` in Table 13).

Reproduce (from a native build dir `b`, at most -j8):

```
fpga/study/trace_all.sh b/nullGC_headless b/fpga/trace/gxt_stat traces 8      # ~1 min , 400 MB
fpga/study/run_study.sh b/fpga/study/gx_study traces res 8                    # ~2-4 min , 94 configs x 18 programs + cache sweep
python3 fpga/study/study_report.py res/all.csv > tables.md
```

Traces made before the PE records were added (`docs/fpga/TRACE.md`, type 15) have no sync kinds or observations: `obs` then behaves like `lazy`. Re-trace before using it.

The numbers below came from worktree `port/fpga-prep` (base `63f926c`) plus this change, built with gcc RelWithDebInfo. gcc and clang builds give byte-identical output.

## 3. The model

`gx_study` (`fpga/study/`) reads a `--gx-trace` file (`docs/fpga/TRACE.md`) one frame at a time. It feeds each frame to any number of model instances, one per configuration. It is cycle-approximate: one engine clock at a time, skipping idle stretches to the next event. It is not bit-exact and computes no pixels.

### 3.1 Windows and tiles

The ARM bins a run of draws (a "window") and hands it to the engine.

- A window always ends at an EFB copy, a CPU EFB peek/poke, or a reset.
- It also ends at a draw-done or token if `b_sync=1` (the default: COMMANDS.md v0.1, every sync a blocking FENCE), at an observed draw-done or token if `b_sync=2` (`obs`: the CPU read PE_ISR or PE_TOKEN, or wrote PE_ISR, before the next sync; the trace's PE records, `docs/fpga/TRACE.md`), never if `b_sync=0` (`lazy`, a bound), and at a texture invalidate if `b_inval=1`.
- The engine renders a window tile by tile (row-major; serpentine and Z order are options). Within a tile it renders each draw's triangles in submission order, which gives the same per-pixel order as the trace.

For each tile:

0. **Commands** (`cmd=1`, the default; off with `fbi=1`). Before the tile starts, the engine reads from DDR3, on the port's low-priority queue with the FB transfers: its tile table entry (16 bytes) and list chunks (15 refs in 64 bytes), every prim record it references (21 words, plus 12 words a colour and 18 a texture coordinate for a prim with pixels in the trace), and the state record of every draw whose state is not in the state store (`st_slots` = 4 slots, LRU; a miss reads the whole record, 32 + 768 bytes). Sizes follow COMMANDS.md and the C model's accounting.
1. **FB load.**
   - Colour is loaded unless the tile is in the cleared state (`skip`), or the window's first draw on the tile writes all 1,024 pixels without reading the destination (`cover`).
   - Z is loaded only when a draw in the window tests Z, and not in the same two cases (for `cover`, the first draw must also write Z with ALWAYS).
   - Two tile buffers ping-pong: the load of tile k+1 overlaps the shading of tile k.
   - Tile k+2 waits until tile k's store has completed.
2. **ISP.** Each triangle costs 4 + (rows of its bounding box in the tile) clocks: a 32-lane, row-a-clock rasterizer like polly2 r8.
   - The ISP runs at most one tile ahead of the TSP.
   - An "overwrite only" draw is one with Z test and update on, Z before texturing, colour update on, and no alpha kill, blend, logic op or Z texture (`gxt_state_overwrite`).
   - Consecutive overwrite-only triangles on a tile form an HSR batch of up to `batch` triangles (default 64). The TSP shades only the last-written pixel of each position in the batch, in raster order, after the ISP has finished the batch.
   - Any other draw is shaded in submission order as the trace shaded it (its early-Z results included). The TSP can start on each triangle once the ISP has finished it.
3. **TSP front.**
   - Each shaded pixel produces one queue entry per texture sample (a "group": its bilinear/trilinear taps' distinct cache lines). An untextured pixel produces one empty entry, to keep results in order.
   - An indirect stage samples all 4 pixels of a quad, because their texels go into the LOD. The quad's first shaded pixel also carries the indirect groups of the pixels that are not shaded.
   - A pixel occupies the front for max(1, groups / `tsp`, TEV stages / `tev`) clocks, with `tsp` = 1 group a clock and `tev` = 1 stage a clock by default (a recirculating TEV).
   - Entries wait for the ISP and for a free queue slot.
4. **Texture queue and cache.** See 3.2.
5. **Store and copies.**
   - When all of a tile's entries are served, its colour is stored if it was written, and Z if it was written.
   - Nothing is stored if the window ends with a copy that clears the whole tile (`fuse`). In that case the copy's share of the tile goes from the tile buffer to DDR3.
   - A clear's width is rounded up to a multiple of 4, as in the renderers. The copied pixels are not.
   - A tile that leaves the cleared state stores both planes, because the clear values were never written to memory.
   - `dirty` stores only the 32-byte chunks written. `bpp=3` packs colour and Z into 24 bits.
   - Copies that are not fused (a window that ended at a sync before the copy, or tiles of the rectangle this window did not touch) read the source from FB memory and write the destination to DDR3.
   - The engine waits for a copy to finish before the next window (barrier).
   - A copy to a texture invalidates the cache lines it overwrote.

The cache is flushed at the start of the first window after any texture invalidate. Within a window, RAM is assumed not to change, because the CPU can only change texture memory safely after a sync. (With early sync acknowledgement that assumption needs the texture-write ordering of section 1, point 5.)

### 3.2 The texture queue (polly2 `tex_fetch4_ob` / `tex_cache_4p_1c`, extended)

Reused from polly2 `main` (the owner's MIT code; ideas only, no RTL in this tree):

- A request queue (`q`, default 32) carrying each group's line addresses.
- A cache with group-atomic serving: an entry is served when all its lines are present, at `hits` groups a clock (default 1).
- Demand issue of the oldest entry's missing lines, one request a clock.
- A walker that probes one queued entry a clock, up to `look` entries ahead. It issues the first missing line that is not in flight as a prefetch, at most `pf` prefetches in flight (default 4, plus 4 demand). Its position persists across misses.
- Hold registers: a line that arrives for the oldest entry counts as present for that entry even if a conflicting fill evicts it. This prevents direct-mapped thrash livelock.

polly2 serves strictly in order and runs the walker only while the head waits. Both are the default (`polly2` configs).

Extensions, each a parameter:

- `walk=1`: the walker runs every clock.
- `hum=1`: hit-under-miss. Any entry whose lines are present is served, however far behind a miss it is (the walker always runs). Its result is assumed to wait in a reorder buffer, and its queue slot frees when everything before it is served. So the queue depth is also the reorder window.
- `ideal=1`: every access hits.
- Indirect port: as described in point 6 of section 1.
  - Indirect-stage samples (`IND`) are served by their own in-order port ahead of the direct samples. They share the cache and memory.
  - A dependent sample (`DEP`, `docs/fpga/TRACE.md`) gets its address `dep_lat` = 4 clocks after its pixel's indirect sample is served (the `ind` preset also runs 12, 24 and 40). Until then the walker cannot see its lines.
  - `dep_ign=1` gives the address at once, which is the reference for the penalty.
  - `synth=1` adds the synthetic bump-map fetch to every textured pixel.

Cache lines are guest physical addresses (TMEM addresses in a separate space) divided by the line size. An RGBA8 tap touches its AR byte and its GB byte 32 bytes later. Cache sizes, line sizes and ways are parameters, with LRU replacement.

### 3.3 Memories (`gxs_mem.cpp`, checked by `gx_study --selftest` against BOARD.md 5.2 and 5.4)

**DDR3: the f2sdram 64-bit port at the engine clock.**

- Read latency = `dd_lat` (160 ns) + uniform(0, `dd_spread` = 80 ns), plus `dd_tail` (320 ns) for 5% of reads. That is 21.6 clocks on average at 100 MHz.
- Then 1 beat (8 bytes) a clock. Reads return in order, with up to 16 in flight (polly2's `DDR_OUT`).
- Writes hold the command port for their beats.
- `dd_busy` gives the share of the port the ARM and scaler take. It stretches beats and latency.
- The latency range is a guess (BOARD.md 6.3 [U]). Table 6 sweeps 80-640 ns.

**SDRAM: the 32 MB module (AS4C16M16SA-6 / W9825G6KH-6), 16 bits wide.**

- Clocked at 100 MHz (CL2), 133 or 167 MHz (CL3), with the -6 timings in clocks (tRCD, tRP, tRAS, tRRD, tWR, tRFC, tREFI).
- 4 banks, 1 KB rows, open-row policy. Bank = address bits 10-11.
- One command a clock. A bank can activate while another bank's data is on the bus (an idealised controller: real ones are worse).
- A precharge can come no earlier than CL-1 clocks before a read's last beat.
- Read/write turnaround, refresh every 7.8 us, 1 controller clock per access, 2 clocks to cross back to the engine clock.
- Selftest:
  - sequential reads 197 MB/s;
  - same-bank row misses 21 clocks per 32-byte line;
  - bank-interleaved misses 16.3 clocks;
  - 133 MHz sequential 262 MB/s.

**Sharing and placement.**

- Each memory has one controller with two queues: texture fills first, FB, copy and command-stream transfers second, never preempted. The command stream always goes to DDR3 (the ARM writes it there).
- FB transfers are 256-byte bursts. Colour tiles are at 0x1800000 and Z at 0x1C00000, 4 KB a tile, so a tile spans the four banks.
- With textures in SDRAM (`tex=sd`), guest RAM is assumed to be mirrored into the SDRAM at the same addresses, at no cost.

### 3.4 Cycle budget assumptions

- Engine at 100 MHz (133 MHz in `clk133`).
- Shading at 1 pixel and 1 texture group a clock, TEV stages 1 a clock: a 16-stage pixel takes 16 clocks (`tev16`: all in one).
- 32-lane ISP at a row a clock plus 4 clocks a triangle a tile.
- At 60 fps a frame is 1.67 M clocks.

These match polly2 (TSP 1 px/clk, ISP row or chunk a clock, 112.5 MHz top clock).

The "fps" columns give what the engine alone could do: 100 MHz divided by engine clocks a frame. They ignore the CPU, the ARM's setup and binning, and the vertical retrace.

## 4. Results

Columns are named after the configs in `gxs_main.cpp` (`p_tex`, `p_sys`, `p_lat`, `p_fb`, `p_ind`, `p_misc`). `study_report.py` generates these tables from `res/all.csv`.

### Table 1: the workload (per frame, averages of 5 frames after 1 warm-up frame)

| program | pixels shaded | texture groups | dependent | groups/px | 32 B line accesses | distinct lines KB | windows | tile visits | Mclk ideal | fps ideal | tsp waits for isp % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 165901 | 165901 | 0 | 1.0 | 331802 | 68 | 114.0 | 334 | 0.17 | 598 | 0.9 |
| swiss | 760936 | 1829071 | 614400 | 2.4 | 1867860 | 68 | 1.0 | 300 | 1.83 | 55 | 0.0 |
| CubedTile | 341080 | 341080 | 0 | 1.0 | 682161 | 1258 | 1.0 | 230 | 0.34 | 293 | 0.1 |
| 3D_Light1 | 84782 | 84782 | 0 | 1.0 | 181551 | 26 | 1.0 | 87 | 0.11 | 878 | 25.6 |
| 3D_Light1_ab | 67759 | 67759 | 0 | 1.0 | 147504 | 26 | 1.0 | 57 | 0.11 | 943 | 36.1 |
| 3D_Light2 | 49883 | 49883 | 0 | 1.0 | 104614 | 19 | 1.0 | 70 | 0.07 | 1394 | 30.4 |
| 3D_Light3 | 49513 | 5076 | 0 | 0.1 | 14700 | 12 | 1.0 | 105 | 0.15 | 666 | 37.6 |
| 3D_Light3_a | 54663 | 5076 | 0 | 0.1 | 14706 | 12 | 1.0 | 84 | 0.11 | 909 | 5.3 |
| 3D_Light4 | 31225 | 31225 | 0 | 1.0 | 72702 | 26 | 1.0 | 100 | 0.05 | 2183 | 31.8 |
| 3D_sample1 | 26051 | 26051 | 0 | 1.0 | 59853 | 17 | 1.0 | 61 | 0.03 | 3791 | 1.2 |
| 3D_sample2 | 22587 | 22587 | 0 | 1.0 | 69741 | 369 | 1.0 | 62 | 0.02 | 4306 | 2.7 |
| 3D_sample3 | 136435 | 136435 | 0 | 1.0 | 424926 | 672 | 1.0 | 150 | 0.14 | 730 | 0.4 |
| 3D_sample4 | 147132 | 147132 | 0 | 1.0 | 147132 | 0 | 1.0 | 136 | 0.15 | 672 | 1.2 |
| 3D_sample5 | 170838 | 170838 | 0 | 1.0 | 347453 | 19 | 1.0 | 153 | 0.17 | 579 | 1.0 |
| unlim3d | 183335 | 183335 | 0 | 1.0 | 243790 | 359 | 1.4 | 182 | 0.18 | 545 | 0.0 |
| cube_tex | 344990 | 344990 | 0 | 1.0 | 732388 | 95 | 1.0 | 300 | 0.34 | 290 | 0.0 |
| fbo | 1045532 | 1013954 | 0 | 1.0 | 2027909 | 1456 | 3.0 | 900 | 1.05 | 96 | 0.0 |
| gl2gears | 341376 | 341376 | 0 | 1.0 | 682752 | 0 | 129.8 | 646 | 0.35 | 286 | 2.3 |

### Table 2: texturing alone, slowdown in % over no texture misses (t_ideal)

| program | noq_dd | polly2_dd | walk_dd | hum_dd | hum64_dd | hum_dd_busy50 | hum_dd_l320 | polly2_sd100 | hum_sd100 | hum_sd133 | hum_sd167 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 20.8 | 20.5 | 5.9 | 5.2 | 2.0 | 12.0 | 14.1 | 24.6 | 9.7 | 4.8 | 2.3 |
| swiss | 53.6 | 1.6 | 0.5 | 0.5 | 0.0 | 2.0 | 2.7 | 1.3 | 0.3 | 0.1 | 0.1 |
| CubedTile | 217.2 | 203.4 | 90.4 | 79.1 | 29.9 | 153.4 | 171.7 | 241.2 | 169.8 | 115.7 | 81.6 |
| 3D_Light1 | 11.7 | 11.1 | 6.4 | 4.5 | 1.6 | 9.2 | 10.0 | 14.2 | 9.7 | 6.8 | 4.8 |
| 3D_Light1_ab | 12.1 | 11.5 | 6.6 | 4.5 | 1.6 | 9.5 | 10.4 | 14.7 | 10.1 | 7.0 | 4.9 |
| 3D_Light2 | 12.6 | 11.4 | 7.5 | 5.2 | 2.2 | 10.5 | 11.0 | 15.6 | 11.7 | 8.4 | 6.1 |
| 3D_Light3 | 3.8 | 3.4 | 2.1 | 1.4 | 0.5 | 2.9 | 3.2 | 4.5 | 3.1 | 2.1 | 1.5 |
| 3D_Light3_a | 5.2 | 4.6 | 2.8 | 1.9 | 0.5 | 4.0 | 4.5 | 6.1 | 4.3 | 2.9 | 2.0 |
| 3D_Light4 | 35.8 | 33.2 | 19.0 | 13.5 | 4.6 | 27.3 | 30.6 | 41.3 | 26.9 | 18.3 | 12.7 |
| 3D_sample1 | 32.6 | 32.2 | 17.4 | 11.4 | 3.8 | 24.6 | 26.9 | 40.2 | 25.8 | 17.4 | 11.7 |
| 3D_sample2 | 1641.8 | 866.8 | 868.1 | 851.3 | 520.3 | 1399.6 | 1581.9 | 1956.0 | 1919.0 | 1440.9 | 1144.8 |
| 3D_sample3 | 292.0 | 254.3 | 145.0 | 119.6 | 52.5 | 227.3 | 248.1 | 303.5 | 268.2 | 191.5 | 144.0 |
| 3D_sample4 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| 3D_sample5 | 5.5 | 5.4 | 3.0 | 2.0 | 0.8 | 4.3 | 4.8 | 6.7 | 4.4 | 2.9 | 2.0 |
| unlim3d | 144.6 | 139.9 | 28.2 | 22.8 | 10.9 | 50.7 | 65.2 | 130.0 | 53.7 | 28.7 | 17.6 |
| cube_tex | 15.5 | 14.7 | 7.4 | 3.6 | 1.2 | 9.6 | 11.0 | 20.1 | 11.1 | 7.2 | 4.9 |
| fbo | 84.4 | 83.4 | 33.6 | 28.2 | 9.3 | 56.9 | 63.7 | 98.7 | 63.6 | 42.8 | 29.4 |
| gl2gears | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| **all (sum of clocks)** | **71.2** | **47.8** | **22.4** | **19.2** | **8.0** | **37.3** | **42.1** | **59.5** | **42.5** | **29.3** | **21.2** |
| **worst** | **1641.8** | **866.8** | **868.1** | **851.3** | **520.3** | **1399.6** | **1581.9** | **1956.0** | **1919.0** | **1440.9** | **1144.8** |

### Table 3: texture fill traffic (32 KB direct mapped, 32 B lines, hit under miss)

| program | line hit % | fills/frame | KB/frame | MB/s at 60 fps | ddr3 port busy % | sdram 133 busy % |
|---|---:|---:|---:|---:|---:|---:|
| 240p | 99.34 | 2189 | 68.4 | 4.2 | 5.0 | 16.3 |
| swiss | 99.87 | 2414 | 75.4 | 4.6 | 0.5 | 2.6 |
| CubedTile | 93.15 | 46694 | 1459.2 | 89.7 | 30.5 | 77.3 |
| 3D_Light1 | 99.51 | 892 | 27.9 | 1.7 | 3.0 | 9.9 |
| 3D_Light1_ab | 99.40 | 892 | 27.9 | 1.7 | 3.2 | 10.5 |
| 3D_Light2 | 99.39 | 638 | 19.9 | 1.2 | 3.4 | 10.9 |
| 3D_Light3 | 97.39 | 384 | 12.0 | 0.7 | 1.0 | 4.1 |
| 3D_Light3_a | 97.33 | 392 | 12.3 | 0.8 | 1.4 | 5.2 |
| 3D_Light4 | 98.57 | 1038 | 32.4 | 2.0 | 8.0 | 24.2 |
| 3D_sample1 | 99.01 | 590 | 18.4 | 1.1 | 8.0 | 24.0 |
| 3D_sample2 | 60.15 | 27794 | 868.6 | 53.4 | 50.4 | 94.6 |
| 3D_sample3 | 93.76 | 26529 | 829.0 | 50.9 | 35.3 | 81.1 |
| 3D_sample4 | 100.00 | 1 | 0.0 | 0.0 | 0.0 | 1.1 |
| 3D_sample5 | 99.81 | 651 | 20.3 | 1.2 | 1.5 | 5.5 |
| unlim3d | 95.18 | 11750 | 367.2 | 22.6 | 20.9 | 60.9 |
| cube_tex | 99.52 | 3526 | 110.2 | 6.8 | 4.0 | 12.5 |
| fbo | 97.26 | 55624 | 1738.3 | 106.8 | 16.6 | 45.9 |
| gl2gears | 100.00 | 0 | 0.0 | 0.0 | 0.0 | 0.0 |

These numbers (and the ones of this table in the text) are from the second version of the prim record and the measured rasterizer rules (COMMANDS.md 5.4, docs/hw/GX_RASTER.md). The other tables were made before them and were not rerun; here the texture fills moved by 0.5% in total.

### Table 3b: the command stream next to the texture fills: ddr3 KB per frame (s_hyp: textures in ddr3, fb in sdram)

| program | texture fills | tile lists | prim records | states (upper bound) | commands total | ddr3 busy % | ddr3 busy % w/o commands | clocks vs w/o commands % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 68 | 26 | 116 | 89 | 231 | 4.4 | 2.7 | 0.0 |
| swiss | 78 | 26 | 406 | 152 | 584 | 8.7 | 4.7 | 0.4 |
| CubedTile | 1459 | 18 | 127 | 96 | 241 | 27.4 | 25.3 | 0.3 |
| 3D_Light1 | 28 | 47 | 1928 | 60 | 2035 | 57.5 | 15.1 | 11.0 |
| 3D_Light1_ab | 28 | 49 | 1971 | 60 | 2080 | 72.8 | 22.7 | 34.6 |
| 3D_Light2 | 20 | 36 | 1411 | 30 | 1477 | 58.6 | 22.6 | 30.5 |
| 3D_Light3 | 12 | 27 | 932 | 74 | 1033 | 36.4 | 14.1 | 3.8 |
| 3D_Light3_a | 12 | 19 | 713 | 77 | 809 | 35.1 | 15.8 | 4.5 |
| 3D_Light4 | 32 | 23 | 819 | 21 | 863 | 30.6 | 13.0 | 0.3 |
| 3D_sample1 | 21 | 5 | 55 | 46 | 106 | 27.4 | 23.4 | 0.3 |
| 3D_sample2 | 869 | 5 | 57 | 46 | 108 | 40.9 | 38.3 | 0.6 |
| 3D_sample3 | 830 | 41 | 1104 | 2932 | 4077 | 58.8 | 27.8 | 36.9 |
| 3D_sample4 | 0 | 19 | 514 | 1 | 534 | 18.7 | 9.9 | 0.2 |
| 3D_sample5 | 23 | 13 | 197 | 36 | 246 | 13.3 | 9.6 | 0.4 |
| unlim3d | 367 | 14 | 83 | 52 | 149 | 15.8 | 14.1 | 0.1 |
| cube_tex | 110 | 23 | 131 | 2 | 156 | 5.9 | 4.8 | 0.0 |
| fbo | 1757 | 70 | 284 | 5 | 359 | 11.8 | 10.8 | 0.1 |
| gl2gears | 0 | 51 | 196 | 102 | 349 | 2.7 | 1.7 | 0.0 |
| **all** | **5715** | **511** | **11044** | **3882** | **15436** |  |  |  |

### Table 4: cache size, line and ways: line hit % (all programs' accesses together) and fill KB per frame (sum over programs)

| line, ways | 2 KB | 4 KB | 8 KB | 16 KB | 32 KB | 64 KB | 128 KB | 256 KB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 32 B, 1 way | 94.84 / 13145 | 96.60 / 8667 | 97.39 / 6643 | 97.65 / 5983 | 97.76 / 5698 | 97.86 / 5449 | 97.97 / 5167 | 98.06 / 4944 |
| 32 B, 2 way | 97.21 / 7099 | 97.35 / 6763 | 97.42 / 6585 | 97.69 / 5874 | 97.79 / 5638 | 97.88 / 5405 | 97.98 / 5154 | 98.07 / 4912 |
| 32 B, 4 way | 97.38 / 6668 | 97.47 / 6442 | 97.54 / 6276 | 97.70 / 5858 | 97.79 / 5629 | 97.87 / 5431 | 97.97 / 5163 | 98.07 / 4918 |
| 64 B, 1 way | 96.24 / 17439 | 97.42 / 11981 | 98.27 / 8021 | 98.54 / 6783 | 98.67 / 6176 | 98.75 / 5774 | 98.84 / 5391 | 98.91 / 5072 |
| 64 B, 2 way | 98.10 / 8793 | 98.23 / 8214 | 98.31 / 7841 | 98.56 / 6695 | 98.69 / 6087 | 98.76 / 5738 | 98.84 / 5368 | 98.91 / 5056 |
| 64 B, 4 way | 98.23 / 8194 | 98.33 / 7734 | 98.43 / 7280 | 98.57 / 6641 | 98.69 / 6068 | 98.76 / 5770 | 98.84 / 5371 | 98.91 / 5071 |
| 128 B, 1 way | 96.50 / 28667 | 97.94 / 16829 | 98.80 / 9814 | 99.06 / 7677 | 99.19 / 6612 | 99.26 / 6024 | 99.32 / 5547 | 99.37 / 5161 |
| 128 B, 2 way | 98.67 / 10919 | 98.79 / 9921 | 98.87 / 9256 | 99.08 / 7513 | 99.21 / 6457 | 99.27 / 5980 | 99.33 / 5516 | 99.37 / 5148 |
| 128 B, 4 way | 98.78 / 10023 | 98.88 / 9195 | 98.98 / 8345 | 99.10 / 7397 | 99.22 / 6424 | 99.27 / 6015 | 99.33 / 5518 | 99.37 / 5168 |

Compulsory (distinct 32 B lines since the last invalidate, summed over programs): 4500 KB per frame.

### Table 5: per program line hit % vs cache size (32 B lines, direct mapped / 2 way)

| program | 2 KB | 4 KB | 8 KB | 16 KB | 32 KB | 64 KB | 128 KB | 256 KB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 98.9/99.2 | 99.2/99.2 | 99.3/99.3 | 99.3/99.3 | 99.3/99.3 | 99.3/99.3 | 99.3/99.3 | 99.3/99.3 |
| swiss | 98.6/99.8 | 99.6/99.8 | 99.8/99.8 | 99.8/99.9 | 99.9/99.9 | 99.9/99.9 | 99.9/99.9 | 99.9/99.9 |
| CubedTile | 90.9/92.0 | 91.9/92.0 | 92.2/92.2 | 92.8/93.3 | 93.2/93.4 | 93.4/93.6 | 93.7/93.8 | 93.9/94.0 |
| 3D_Light1 | 98.9/98.9 | 99.1/99.1 | 99.2/99.3 | 99.4/99.4 | 99.5/99.5 | 99.5/99.5 | 99.5/99.5 | 99.5/99.5 |
| 3D_Light1_ab | 98.7/98.7 | 98.9/98.9 | 99.0/99.1 | 99.2/99.2 | 99.4/99.4 | 99.4/99.4 | 99.4/99.4 | 99.4/99.4 |
| 3D_Light2 | 99.1/99.1 | 99.2/99.2 | 99.2/99.2 | 99.3/99.4 | 99.4/99.4 | 99.4/99.4 | 99.4/99.4 | 99.4/99.4 |
| 3D_Light3 | 94.2/94.4 | 95.9/95.9 | 96.6/96.9 | 97.0/97.1 | 97.4/97.4 | 97.4/97.4 | 97.4/97.4 | 97.4/97.4 |
| 3D_Light3_a | 94.1/94.4 | 95.8/95.9 | 96.5/96.8 | 97.0/97.1 | 97.3/97.3 | 97.3/97.3 | 97.3/97.3 | 97.3/97.3 |
| 3D_Light4 | 97.7/97.7 | 97.8/97.9 | 98.0/98.1 | 98.3/98.5 | 98.5/98.8 | 98.5/98.8 | 98.8/98.8 | 98.8/98.8 |
| 3D_sample1 | 97.4/97.4 | 98.2/98.3 | 98.5/98.6 | 98.7/98.9 | 99.0/99.1 | 99.1/99.1 | 99.1/99.1 | 99.1/99.1 |
| 3D_sample2 | 51.1/51.2 | 51.9/54.8 | 52.5/55.6 | 56.8/56.5 | 59.8/60.5 | 65.0/64.2 | 71.0/69.9 | 77.6/77.6 |
| 3D_sample3 | 65.8/91.6 | 92.7/92.7 | 92.9/92.8 | 93.4/93.4 | 93.8/93.7 | 94.1/94.2 | 94.6/94.6 | 94.8/94.8 |
| 3D_sample4 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 |
| 3D_sample5 | 99.6/99.6 | 99.7/99.7 | 99.7/99.7 | 99.8/99.8 | 99.8/99.8 | 99.8/99.8 | 99.8/99.8 | 99.8/99.8 |
| unlim3d | 94.9/94.9 | 95.0/95.0 | 95.1/95.1 | 95.1/95.2 | 95.2/95.2 | 95.2/95.2 | 95.2/95.2 | 95.3/95.3 |
| cube_tex | 91.2/97.9 | 91.2/98.0 | 98.2/98.0 | 99.4/99.3 | 99.5/99.5 | 99.6/99.6 | 99.6/99.6 | 99.6/99.6 |
| fbo | 96.9/97.2 | 96.9/97.2 | 97.2/97.2 | 97.2/97.2 | 97.3/97.2 | 97.3/97.3 | 97.3/97.3 | 97.3/97.3 |
| gl2gears | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 | 100.0/100.0 |

### Table 6: ddr3 latency x lookahead (hit under miss, texturing alone): slowdown % over t_ideal, all programs (sum of clocks) / worst program

| latency | look 0 | look 8 | look 16 | look 32 | look 64 | look 128 | look 256 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 80 ns (8 clk) + spread | 28.3 / 1019.4 (3D_sample2) | 11.2 / 508.2 (3D_sample2) | 9.7 / 506.9 (3D_sample2) | 9.6 / 506.9 (3D_sample2) |  |  |  |
| 160 ns (16 clk) + spread | 48.2 / 1600.9 (3D_sample2) | 22.6 / 853.4 (3D_sample2) | 19.8 / 851.3 (3D_sample2) | 19.2 / 851.3 (3D_sample2) | 8.0 / 520.3 (3D_sample2) |  |  |
| 320 ns (32 clk) + spread | 89.1 / 2788.8 (3D_sample2) |  | 43.0 / 1582.3 (3D_sample2) | 42.1 / 1581.9 (3D_sample2) | 18.5 / 907.3 (3D_sample2) | 9.5 / 564.2 (3D_sample2) |  |
| 640 ns (64 clk) + spread |  |  |  | 88.7 / 3056.9 (3D_sample2) | 45.0 / 1762.9 (3D_sample2) | 21.4 / 1014.7 (3D_sample2) | 16.6 / 980.2 (3D_sample2) |

### Table 7: textures + frame buffer, syncs end windows: engine frames per second (100 MHz, 1 px/clk)

| program | v01 | hyp | hyp_sd133 | sd100 | sd133 | sd167 | v01_dd | dd | texsd133_fbdd | hyp_texideal | hyp_nocmd | dd_nocmd |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 57 | 57 | 76 | 56 | 74 | 93 | 222 | 222 | 229 | 57 | 57 | 232 |
| swiss | 39 | 54 | 54 | 54 | 55 | 55 | 50 | 54 | 55 | 55 | 54 | 54 |
| CubedTile | 56 | 71 | 88 | 46 | 61 | 75 | 107 | 116 | 114 | 72 | 71 | 119 |
| 3D_Light1 | 175 | 175 | 214 | 170 | 209 | 240 | 261 | 261 | 266 | 175 | 188 | 435 |
| 3D_Light1_ab | 225 | 225 | 262 | 218 | 254 | 276 | 275 | 275 | 280 | 225 | 283 | 476 |
| 3D_Light2 | 232 | 232 | 276 | 227 | 270 | 298 | 330 | 330 | 332 | 233 | 285 | 530 |
| 3D_Light3 | 174 | 174 | 220 | 173 | 218 | 257 | 318 | 318 | 324 | 175 | 180 | 360 |
| 3D_Light3_a | 195 | 195 | 246 | 193 | 244 | 288 | 348 | 348 | 355 | 195 | 202 | 424 |
| 3D_Light4 | 160 | 160 | 212 | 155 | 206 | 258 | 350 | 350 | 358 | 160 | 160 | 472 |
| 3D_sample1 | 407 | 407 | 490 | 394 | 476 | 541 | 685 | 685 | 699 | 409 | 414 | 745 |
| 3D_sample2 | 251 | 251 | 270 | 142 | 181 | 217 | 296 | 296 | 215 | 409 | 254 | 307 |
| 3D_sample3 | 74 | 75 | 83 | 69 | 87 | 103 | 98 | 99 | 111 | 96 | 101 | 186 |
| 3D_sample4 | 129 | 129 | 171 | 129 | 171 | 213 | 332 | 332 | 332 | 129 | 129 | 356 |
| 3D_sample5 | 123 | 123 | 161 | 121 | 160 | 196 | 298 | 298 | 301 | 123 | 123 | 315 |
| unlim3d | 74 | 91 | 121 | 78 | 103 | 129 | 217 | 246 | 261 | 92 | 91 | 254 |
| cube_tex | 32 | 53 | 71 | 52 | 68 | 85 | 140 | 188 | 186 | 53 | 53 | 193 |
| fbo | 13 | 22 | 28 | 18 | 24 | 30 | 44 | 56 | 54 | 22 | 22 | 56 |
| gl2gears | 17 | 22 | 29 | 22 | 29 | 37 | 79 | 91 | 91 | 22 | 22 | 94 |

### Table 8: the same, sdram data bus busy % / ddr3 port busy %

| program | v01 | hyp | hyp_sd133 | sd100 | sd133 | sd167 | v01_dd | dd | texsd133_fbdd | hyp_texideal | hyp_nocmd | dd_nocmd |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 99/4 | 99/4 | 99/6 | 99/4 | 99/5 | 98/6 | 0/112 | 0/112 | 7/113 | 99/4 | 99/3 | 0/110 |
| swiss | 74/6 | 0/8 | 0/8 | 3/8 | 3/8 | 2/8 | 0/31 | 0/8 | 3/8 | 0/8 | 0/5 | 0/5 |
| CubedTile | 98/22 | 98/27 | 92/34 | 98/9 | 97/12 | 97/15 | 0/88 | 0/84 | 65/62 | 99/14 | 98/25 | 0/83 |
| 3D_Light1 | 92/52 | 92/52 | 85/64 | 92/50 | 85/62 | 78/71 | 0/112 | 0/112 | 4/113 | 93/52 | 99/15 | 0/92 |
| 3D_Light1_ab | 78/69 | 78/69 | 69/80 | 79/66 | 69/77 | 60/83 | 0/108 | 0/108 | 4/109 | 78/68 | 98/23 | 0/79 |
| 3D_Light2 | 80/55 | 80/55 | 72/66 | 81/53 | 72/64 | 64/70 | 0/107 | 0/107 | 4/106 | 80/55 | 98/23 | 0/87 |
| 3D_Light3 | 92/34 | 92/34 | 87/43 | 92/34 | 88/43 | 82/50 | 0/104 | 0/104 | 3/106 | 92/34 | 95/14 | 0/75 |
| 3D_Light3_a | 95/33 | 95/33 | 90/42 | 95/33 | 91/41 | 86/49 | 0/101 | 0/101 | 3/103 | 95/33 | 99/16 | 0/84 |
| 3D_Light4 | 99/28 | 99/28 | 99/37 | 99/26 | 99/35 | 99/44 | 0/115 | 0/115 | 6/116 | 99/27 | 99/13 | 0/111 |
| 3D_sample1 | 96/37 | 96/37 | 87/45 | 97/35 | 88/42 | 80/48 | 0/103 | 0/103 | 6/103 | 96/36 | 98/33 | 0/102 |
| 3D_sample2 | 60/50 | 60/50 | 48/54 | 97/13 | 93/16 | 89/19 | 0/77 | 0/77 | 73/32 | 97/37 | 60/48 | 0/76 |
| 3D_sample3 | 69/58 | 66/58 | 56/65 | 91/46 | 86/58 | 81/69 | 0/99 | 0/99 | 36/99 | 85/65 | 89/28 | 0/92 |
| 3D_sample4 | 99/17 | 99/17 | 99/23 | 99/17 | 99/23 | 98/29 | 0/108 | 0/108 | 1/108 | 99/17 | 99/10 | 0/95 |
| 3D_sample5 | 98/13 | 98/13 | 97/17 | 98/13 | 97/17 | 95/21 | 0/91 | 0/91 | 3/91 | 98/13 | 98/10 | 0/87 |
| unlim3d | 99/13 | 99/16 | 99/21 | 99/10 | 99/13 | 98/16 | 0/109 | 0/108 | 38/103 | 99/11 | 99/14 | 0/107 |
| cube_tex | 99/3 | 99/6 | 99/8 | 99/5 | 99/6 | 98/8 | 0/122 | 0/107 | 9/103 | 99/5 | 99/5 | 0/106 |
| fbo | 99/7 | 98/12 | 95/15 | 99/6 | 98/7 | 97/9 | 0/104 | 0/91 | 37/76 | 99/7 | 98/11 | 0/89 |
| gl2gears | 99/2 | 99/3 | 99/4 | 99/3 | 99/4 | 99/4 | 0/122 | 0/112 | 0/112 | 99/3 | 99/2 | 0/112 |

### Table 9: syncs per frame, and windows that end only at observed syncs (obs) or at no sync (lazy, a bound): engine fps (sdram busy %)

| program | syncs: draw done / token / token+irq | observed | hyp_obs | dd_obs | hyp_lazy | sd133_lazy | dd_lazy | hyp_lazy_texideal |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 114.0 / 0.0 / 0.0 | 114.0 | 57 (99%) | 222 (0%) | 323 (41%) | 378 (47%) | 452 (0%) | 348 (44%) |
| swiss | 1.0 / 0.0 / 0.0 | 1.0 | 54 (0%) | 54 (0%) | 54 (0%) | 55 (3%) | 54 (0%) | 55 (0%) |
| CubedTile | 0.4 / 0.0 / 0.0 | 0.4 | 71 (98%) | 116 (0%) | 77 (86%) | 68 (96%) | 121 (0%) | 85 (95%) |
| 3D_Light1 | 1.0 / 0.0 / 0.0 | 1.0 | 175 (92%) | 261 (0%) | 340 (0%) | 348 (5%) | 340 (0%) | 355 (0%) |
| 3D_Light1_ab | 1.0 / 0.0 / 0.0 | 1.0 | 225 (78%) | 275 (0%) | 328 (0%) | 335 (4%) | 328 (0%) | 342 (0%) |
| 3D_Light2 | 1.0 / 0.0 / 0.0 | 1.0 | 232 (80%) | 330 (0%) | 410 (0%) | 414 (4%) | 410 (0%) | 421 (0%) |
| 3D_Light3 | 1.0 / 0.0 / 0.0 | 1.0 | 174 (92%) | 318 (0%) | 440 (0%) | 450 (3%) | 440 (0%) | 452 (0%) |
| 3D_Light3_a | 1.0 / 0.0 / 0.0 | 1.0 | 195 (95%) | 348 (0%) | 489 (0%) | 501 (3%) | 490 (0%) | 504 (0%) |
| 3D_Light4 | 1.0 / 0.0 / 0.0 | 1.0 | 160 (99%) | 350 (0%) | 617 (0%) | 643 (9%) | 617 (0%) | 674 (0%) |
| 3D_sample1 | 1.0 / 0.0 / 0.0 | 1.0 | 407 (96%) | 685 (0%) | 957 (0%) | 997 (8%) | 958 (0%) | 1031 (0%) |
| 3D_sample2 | 1.0 / 0.0 / 0.0 | 1.0 | 251 (60%) | 296 (0%) | 335 (0%) | 234 (79%) | 335 (0%) | 1068 (0%) |
| 3D_sample3 | 0.4 / 0.0 / 0.0 | 0.4 | 75 (66%) | 99 (0%) | 107 (17%) | 119 (53%) | 108 (0%) | 136 (21%) |
| 3D_sample4 | 1.0 / 0.0 / 0.0 | 1.0 | 129 (99%) | 332 (0%) | 494 (0%) | 494 (1%) | 494 (0%) | 494 (0%) |
| 3D_sample5 | 1.0 / 0.0 / 0.0 | 1.0 | 123 (98%) | 298 (0%) | 436 (0%) | 438 (4%) | 435 (0%) | 447 (0%) |
| unlim3d | 1.0 / 0.0 / 0.0 | 1.0 | 91 (99%) | 246 (0%) | 118 (88%) | 130 (92%) | 277 (0%) | 123 (91%) |
| cube_tex | 1.0 / 3.0 / 3.0 | 4.0 | 53 (99%) | 188 (0%) | 80 (99%) | 100 (98%) | 229 (0%) | 80 (99%) |
| fbo | 4.0 / 1.0 / 1.0 | 5.0 | 22 (98%) | 56 (0%) | 30 (97%) | 32 (98%) | 61 (0%) | 31 (99%) |
| gl2gears | 1.0 / 281.0 / 281.0 | 282.0 | 22 (99%) | 91 (0%) | 80 (99%) | 106 (99%) | 232 (0%) | 80 (99%) |

### Table 10: frame buffer + copy traffic in sdram (KB per frame: loads + stores + copy reads), sdram 100 MHz

| program | naive | skip | skipcov | fused | fused_dirty | fused_bpp3 | strict | obs | lazy | naive_lazy |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 4469 | 3349 | 3349 | 3349 | 2702 | 2512 | 3349 | 3349 | 240 | 3080 |
| swiss | 6000 | 3600 | 3600 | 0 | 0 | 0 | 8270 | 0 | 0 | 6000 |
| CubedTile | 6502 | 3394 | 3394 | 2674 | 2674 | 2005 | 2674 | 2674 | 2160 | 6502 |
| 3D_Light1 | 4838 | 1020 | 1020 | 1020 | 1020 | 765 | 1020 | 1020 | 0 | 4838 |
| 3D_Light1_ab | 4366 | 670 | 670 | 670 | 670 | 502 | 670 | 670 | 0 | 4366 |
| 3D_Light2 | 4475 | 665 | 665 | 665 | 665 | 499 | 665 | 665 | 0 | 4475 |
| 3D_Light3 | 4904 | 1018 | 1018 | 1018 | 1018 | 763 | 1018 | 1018 | 0 | 4904 |
| 3D_Light3_a | 4710 | 943 | 943 | 943 | 943 | 707 | 943 | 943 | 0 | 4710 |
| 3D_Light4 | 5200 | 1200 | 1200 | 1200 | 1200 | 900 | 1200 | 1200 | 0 | 5200 |
| 3D_sample1 | 4200 | 456 | 456 | 456 | 456 | 342 | 456 | 456 | 0 | 4200 |
| 3D_sample2 | 4208 | 456 | 456 | 456 | 456 | 342 | 456 | 456 | 0 | 4208 |
| 3D_sample3 | 5715 | 1802 | 1802 | 1704 | 1704 | 1278 | 1704 | 1704 | 293 | 5715 |
| 3D_sample4 | 5675 | 1481 | 1481 | 1481 | 1481 | 1111 | 1481 | 1481 | 0 | 5675 |
| 3D_sample5 | 5806 | 1543 | 1543 | 1543 | 1543 | 1157 | 1543 | 1543 | 0 | 5806 |
| unlim3d | 5883 | 2578 | 2578 | 2098 | 2065 | 1573 | 2098 | 2098 | 1440 | 5883 |
| cube_tex | 6000 | 6000 | 3600 | 3600 | 3600 | 2700 | 3600 | 3600 | 2400 | 6000 |
| fbo | 14400 | 14400 | 8816 | 8560 | 8558 | 6420 | 8560 | 8560 | 6160 | 14400 |
| gl2gears | 11142 | 11142 | 8742 | 8742 | 7755 | 6557 | 8742 | 8742 | 2400 | 6000 |

### Table 11: the fused policy in detail (KB per frame), and the stores read back later (oracle)

| program | windows | tile visits | load c | load z | store c | store z | copy read | stores read later | copy write (ddr3) | sdram MB/s at 60 | fps |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 114.0 | 334 | 774 | 0 | 1374 | 600 | 600 | 1334 | 300 | 205.8 | 57 |
| swiss | 1.0 | 300 | 0 | 0 | 0 | 0 | 0 | 0 | 600 | 0.0 | 54 |
| CubedTile | 1.0 | 230 | 0 | 0 | 891 | 891 | 891 | 891 | 1320 | 164.3 | 71 |
| 3D_Light1 | 1.0 | 87 | 0 | 0 | 340 | 340 | 340 | 340 | 600 | 62.7 | 175 |
| 3D_Light1_ab | 1.0 | 57 | 0 | 0 | 223 | 223 | 223 | 223 | 600 | 41.1 | 225 |
| 3D_Light2 | 1.0 | 70 | 0 | 0 | 222 | 222 | 222 | 222 | 600 | 40.8 | 232 |
| 3D_Light3 | 1.0 | 105 | 0 | 0 | 339 | 339 | 339 | 339 | 600 | 62.5 | 174 |
| 3D_Light3_a | 1.0 | 84 | 0 | 0 | 314 | 314 | 314 | 314 | 600 | 58.0 | 195 |
| 3D_Light4 | 1.0 | 100 | 0 | 0 | 400 | 400 | 400 | 400 | 600 | 73.7 | 160 |
| 3D_sample1 | 1.0 | 61 | 0 | 0 | 152 | 152 | 152 | 152 | 600 | 28.0 | 407 |
| 3D_sample2 | 1.0 | 62 | 0 | 0 | 152 | 152 | 152 | 152 | 600 | 28.0 | 251 |
| 3D_sample3 | 1.0 | 150 | 0 | 0 | 568 | 568 | 568 | 568 | 1320 | 104.7 | 75 |
| 3D_sample4 | 1.0 | 136 | 0 | 0 | 494 | 494 | 494 | 494 | 600 | 91.0 | 129 |
| 3D_sample5 | 1.0 | 153 | 0 | 0 | 514 | 514 | 514 | 514 | 600 | 94.8 | 123 |
| unlim3d | 1.4 | 182 | 77 | 0 | 725 | 648 | 648 | 725 | 840 | 128.9 | 91 |
| cube_tex | 1.0 | 300 | 0 | 0 | 1200 | 1200 | 1200 | 1200 | 600 | 221.2 | 53 |
| fbo | 3.0 | 900 | 80 | 336 | 3600 | 2144 | 2400 | 2736 | 2056 | 525.9 | 22 |
| gl2gears | 129.8 | 646 | 1383 | 1383 | 2388 | 2388 | 1200 | 3634 | 600 | 537.1 | 22 |

### Table 12: indirect texturing: slowdown % over the same run w/ dependent addresses known early (dep_ign)

| program | dep groups (synthetic) | real, ddr3 | real, ddr3 polly2 | synthetic, ddr3 | synthetic, ddr3 320 ns | synthetic, sdram 133 | synthetic vs its ideal | synthetic vs no indirect |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 165901 | 0.0 | 0.0 | 1.8 | 2.2 | 1.9 | 3.2 | 105.9 |
| swiss | 1829071 | 0.2 | 0.1 | 11.8 | 11.6 | 11.8 | 1.9 | 61.1 |
| CubedTile | 341080 | 0.0 | 0.0 | 3.6 | 15.1 | 3.9 | 32.4 | 164.7 |
| 3D_Light1 | 84782 | 0.0 | 0.0 | 0.9 | 2.2 | 0.9 | 3.3 | 55.6 |
| 3D_Light1_ab | 67759 | 0.0 | 0.0 | 2.3 | 5.1 | 1.6 | 4.5 | 39.4 |
| 3D_Light2 | 49883 | 0.0 | 0.0 | 1.0 | 2.3 | 1.1 | 3.7 | 49.1 |
| 3D_Light3 | 5076 | 0.0 | 0.0 | 0.5 | 0.9 | 0.4 | 1.5 | 4.9 |
| 3D_Light3_a | 5076 | 0.0 | 0.0 | 0.6 | 1.3 | 0.5 | 2.0 | 6.7 |
| 3D_Light4 | 31225 | 0.0 | 0.0 | 0.6 | 2.8 | 1.6 | 8.8 | 48.5 |
| 3D_sample1 | 26051 | 0.0 | 0.0 | 2.4 | 4.2 | 2.1 | 6.9 | 112.1 |
| 3D_sample2 | 22587 | 0.0 | 0.0 | 0.4 | 0.4 | 0.5 | 438.7 | 961.2 |
| 3D_sample3 | 136435 | 0.0 | 0.0 | 7.8 | 10.5 | 5.4 | 63.7 | 226.7 |
| 3D_sample4 | 147132 | 0.0 | 0.0 | -0.2 | -0.4 | 0.0 | 0.5 | 99.6 |
| 3D_sample5 | 170838 | 0.0 | 0.0 | 0.1 | 0.6 | 0.3 | 1.1 | 101.0 |
| unlim3d | 183335 | 0.0 | 0.0 | 13.9 | 25.2 | 5.2 | 22.7 | 145.4 |
| cube_tex | 344990 | 0.0 | 0.0 | 1.2 | 3.7 | 1.3 | 3.0 | 106.0 |
| fbo | 1013954 | 0.0 | 0.0 | 3.0 | 11.5 | 2.5 | 13.1 | 122.8 |
| gl2gears | 341376 | 0.0 | 0.0 | 0.5 | 1.0 | 0.4 | 0.5 | 98.7 |

### Table 12b: the dependent address latency (dep_lat clocks from the indirect texel to the dependent address; ddr3 160 ns): slowdown % over dep_ign

| program | real 4 | real 12 | real 24 | real 40 | synthetic 4 | synthetic 12 | synthetic 24 | synthetic 40 | real 40: dep wait % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 0.0 | 0.0 | 0.0 | 0.0 | 1.8 | 3.8 | 7.1 | 30.7 | 0.0 |
| swiss | 0.2 | 0.6 | 1.2 | 13.8 | 11.8 | 105.3 | 245.6 | 444.7 | 25.0 |
| CubedTile | 0.0 | 0.0 | 0.0 | 0.0 | 3.6 | 20.1 | 32.4 | 56.6 | 0.0 |
| 3D_Light1 | 0.0 | 0.0 | 0.0 | 0.0 | 0.9 | 3.2 | 6.2 | 29.5 | 0.0 |
| 3D_Light1_ab | 0.0 | 0.0 | 0.0 | 0.0 | 2.3 | 5.0 | 8.2 | 30.0 | 0.0 |
| 3D_Light2 | 0.0 | 0.0 | 0.0 | 0.0 | 1.0 | 3.4 | 6.1 | 28.2 | 0.0 |
| 3D_Light3 | 0.0 | 0.0 | 0.0 | 0.0 | 0.5 | 1.1 | 1.8 | 3.4 | 0.0 |
| 3D_Light3_a | 0.0 | 0.0 | 0.0 | 0.0 | 0.6 | 1.5 | 2.3 | 4.5 | 0.0 |
| 3D_Light4 | 0.0 | 0.0 | 0.0 | 0.0 | 0.6 | 8.0 | 15.5 | 40.7 | 0.0 |
| 3D_sample1 | 0.0 | 0.0 | 0.0 | 0.0 | 2.4 | 6.2 | 11.7 | 36.0 | 0.0 |
| 3D_sample2 | 0.0 | 0.0 | 0.0 | 0.0 | 0.4 | 1.0 | 1.4 | 12.1 | 0.0 |
| 3D_sample3 | 0.0 | 0.0 | 0.0 | 0.0 | 7.8 | 15.3 | 23.0 | 54.8 | 0.0 |
| 3D_sample4 | 0.0 | 0.0 | 0.0 | 0.0 | -0.2 | 0.5 | 2.1 | 25.9 | 0.0 |
| 3D_sample5 | 0.0 | 0.0 | 0.0 | 0.0 | 0.1 | 1.2 | 3.0 | 26.8 | 0.0 |
| unlim3d | 0.0 | 0.0 | 0.0 | 0.0 | 13.9 | 22.9 | 39.9 | 60.3 | 0.0 |
| cube_tex | 0.0 | 0.0 | 0.0 | 0.0 | 1.2 | 3.6 | 7.1 | 31.5 | 0.0 |
| fbo | 0.0 | 0.0 | 0.0 | 0.0 | 3.0 | 10.3 | 17.4 | 41.1 | 0.0 |
| gl2gears | 0.0 | 0.0 | 0.0 | 0.0 | 0.5 | 0.8 | 1.2 | 24.8 | 0.0 |

### Table 13: other parameters, clocks relative to m_base (hit under miss, ddr3 160 ns), % (negative is faster)

| program | hsr0 | batch16 | batch256 | serp | zorder | tev16 | kb8 | kb16 | kb64 | kb16_w2 | line64 | hits2 | clk133 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 240p | 0.0 | 0.0 | 0.0 | 0.1 | 0.0 | 0.0 | 0.7 | 0.2 | -0.1 | 0.1 | -3.1 | -2.3 | 2.7 |
| swiss | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.2 | 0.1 | -0.0 | 0.0 | -0.3 | -16.4 | 0.7 |
| CubedTile | 0.0 | 0.0 | 0.0 | -0.3 | -0.8 | 0.0 | 5.2 | 1.8 | -1.3 | -0.8 | -26.2 | -4.1 | 17.2 |
| 3D_Light1 | 0.0 | 0.0 | 0.0 | 0.8 | 1.2 | 0.0 | 3.4 | 1.4 | -0.2 | 1.2 | -1.7 | -0.9 | 1.7 |
| 3D_Light1_ab | 0.0 | 0.0 | 0.0 | 0.5 | -0.9 | 0.0 | 3.4 | 1.4 | 0.0 | 1.2 | -1.5 | -0.8 | 1.8 |
| 3D_Light2 | 0.0 | 0.0 | 0.0 | 0.9 | -0.7 | 0.0 | 1.5 | 0.8 | -0.1 | 0.3 | -1.3 | -0.8 | 1.9 |
| 3D_Light3 | 0.0 | 0.0 | 0.0 | 0.0 | 1.2 | -9.4 | 0.6 | 0.3 | 0.0 | 0.1 | -0.5 | -0.2 | 0.6 |
| 3D_Light3_a | 0.0 | 0.0 | 0.0 | -0.2 | 1.2 | -27.0 | 0.7 | 0.4 | 0.0 | 0.2 | -0.6 | -0.3 | 0.8 |
| 3D_Light4 | 0.0 | 0.0 | 0.0 | 0.0 | -1.7 | 0.0 | 4.6 | 2.3 | 0.0 | 0.8 | -4.8 | -3.3 | 4.6 |
| 3D_sample1 | 0.0 | 0.0 | 0.0 | 0.3 | 0.0 | 0.0 | 7.1 | 4.1 | -0.7 | 2.0 | -4.1 | -1.4 | 4.8 |
| 3D_sample2 | 0.0 | 0.0 | 0.0 | 2.4 | 1.9 | 0.0 | 14.8 | 6.3 | -10.7 | 6.3 | -20.4 | -0.1 | 25.2 |
| 3D_sample3 | 0.0 | 0.0 | 0.0 | 1.4 | 1.7 | 0.0 | 9.5 | 3.6 | -3.3 | 3.9 | -23.2 | -1.0 | 19.1 |
| 3D_sample4 | 0.0 | 0.0 | 0.0 | -0.3 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| 3D_sample5 | 0.0 | 0.0 | 0.0 | 0.1 | -0.2 | 0.0 | 1.1 | 0.5 | -0.2 | 0.2 | -0.7 | -0.2 | 0.9 |
| unlim3d | 0.0 | 0.0 | 0.0 | 0.0 | 0.3 | 0.0 | 0.6 | 0.4 | -0.1 | 0.1 | -7.6 | -5.1 | 9.2 |
| cube_tex | 16.2 | 0.0 | 0.0 | -0.3 | -0.0 | 0.0 | 10.2 | 1.3 | -0.7 | 1.4 | -1.1 | -0.4 | 2.3 |
| fbo | 0.0 | 0.0 | 0.0 | 0.1 | -0.0 | 0.0 | 0.4 | 0.2 | -0.3 | 0.2 | -14.5 | -2.1 | 9.2 |
| gl2gears | -1.1 | 0.0 | 0.0 | -0.1 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | -0.0 | 0.0 |
| **all** | **0.8** | **0.0** | **0.0** | **0.1** | **0.1** | **-0.7** | **2.5** | **0.8** | **-0.8** | **0.5** | **-8.0** | **-5.9** | **6.3** |

m_clk133 is in engine clocks at 133 MHz: its time per frame is (1 + x/100) * 100/133 of m_base's.


### Notes on the tables

- **The tables are from before the GX arithmetic was corrected from Wii measurements.** The later changes to the model (indirect texels of unshaded pixels, the clear's rounded width) were only run on swiss and 3D_sample2. Swiss gets 1,280 more groups a frame (0.07%) and takes at most 0.4% more clocks in any config; 3D_sample2 does not change.
- **3D_sample2 is bandwidth bound, not latency bound.** It draws a large texture heavily minified without mipmaps, so the hit rate is 60%. It needs 870 KB a frame for 23,000 pixels, and with any queue its 64-bit port is half busy. That is why it is the "worst" in every sweep. Only mipmaps (the game's choice) or 128-byte lines help it.
- **"busy" percentages count data clocks.** On DDR3 that is read beats plus write beats, which go over separate data paths on f2sdram, so the sum can pass 100%. On SDRAM it also includes refresh.
- **gl2gears and 3D_sample4 fetch almost nothing from memory.** Their textures are one or two blocks, so their texture slowdown is 0.
- **Table 12 "synthetic vs no indirect"** is mostly the doubled TSP texture work, not memory.
- **Table 3b's states are an upper bound** (a whole record a state-store miss, section 6). `s_hyp_nocmd` / `s_dd_nocmd` are the same runs without any command-stream reads, which is what earlier versions of this study modelled.

## 5. Findings beyond the five questions

- The tile order (row-major, serpentine, Z order) changes the time by at most 2.5% (Table 13). Within a 32x32 tile, texture locality is already good.
- The HSR batch size (16, 64 or 256 triangles) changes nothing: overwrite-only draws are rare in homebrew.
- Running the engine at 133 MHz cuts the frame time by about 20%. It costs 6% more clocks, because memory latency stays the same in nanoseconds.
- The TEV rate matters only for multi-stage programs: 3D_Light3_a is 27% faster with all TEV stages in one clock.
- Swiss is TSP-bound (2.4 texture groups a pixel). It reaches only 55 fps at 100 MHz even with ideal memory. Two groups a clock gains 16%.
- Syncs between draws are common, and the CPU observes all of them (Table 9): 240p ends 114 windows a frame and gl2gears 130. Texture invalidates are common too: swiss issues 52 a frame, two before each draw. An implementation that turned every invalidate into a window barrier (`fb_strict`) raises swiss's FB traffic from nothing (fused) to 8.3 MB a frame. Invalidates should only mark the cache for a flush.

## 6. Model limits (read before using the numbers)

- **Homebrew only, and a lower bound.** Commercial games use more textures a pixel, larger textures, more indirect texturing, more render-to-texture and more EFB copies.
- **The DDR3 model is a guess.**
  - Fixed latency plus a uniform spread and a 5% tail, in-order returns, 16 in flight, and a constant "busy" share for other masters.
  - There is no real arbitration with the ARM's L2 traffic or the scaler, and no DDR3 bank or row effects.
  - BOARD.md 8.2 describes the measurement that has to replace it. Until then, read the DDR3 rows as "if latency is X".
- **The SDRAM controller is idealised.**
  - Activates overlap other banks' data perfectly, and there is no request reordering or command pipelining overhead beyond 1 clock an access.
  - A PoC controller will be slower, so the SDRAM results are optimistic. The selftest checks it against the datasheet timing, not against a board.
- **Textures in SDRAM are free to get there.** The model mirrors guest RAM into SDRAM at no cost. In reality every texture the game loads or changes has to be copied (by the ARM or the FPGA), and EFB-to-texture copies have to be written to both memories. This favours the "TC in SDRAM" variants.
- **Pixel and texel work comes from the sw renderer.** The visibility and fetch addresses are the sw renderer's. The model assumes the FPGA shades exactly the pixels the trace shaded, plus HSR on overwrite-only batches.
  - Per pixel it moves texture line addresses, not texel values. The TEV, blending and PE are free beyond the per-pixel clock cost.
  - There is no blend read-modify-write stall and no PE pipeline. Fog, alpha test and Z after texturing cost nothing extra.
- **The command stream is approximate.**
  - A state store miss reads the whole state record (800 bytes). The C model reads only the groups that differ from the last state it loaded, so this is an upper bound: for 3D_sample3 the study charges 2.9 MB of states a frame where the C model reads 1.35 MB (MODEL.md finding 6), and its 35% command-stream slowdown would be about half with the C model's figure.
  - Prim records use the C model's sizes and rule (geometry for every ref, attributes only for prims with pixels). The reads only gate the tile's start; their latency is not overlapped with the previous tile's ISP more cleverly than the FB loads are.
- **ISP cost is crude:** 4 clocks plus a clock a bounding-box row per triangle per tile.
  - In the grrlib lighting demos (5,000-11,000 small triangles a frame), the TSP waits for the ISP 25-38% of the time with ideal texturing (Table 1, last column), so there the ISP model matters. Those frames are still short: under 0.15 Mclk.
  - A setup cost of 4 clocks a triangle a tile is optimistic for nullGC's gx_prim (up to 189 words, typically 51, COMMANDS.md 5.4). It should be revisited with the C model.
- **Copies are simplified.**
  - A copy is a full barrier, even if it covers only part of the EFB.
  - The fused copy ignores the vertical filter, which reads one line above and below the tile. A real fused copy needs a line buffer for that.
  - Copy-to-texture invalidates the cache range it wrote, but the model does not charge the coherency work the ARM has to do (BOARD.md 6.4).
- **Window boundaries.**
  - "Strict" (every sync is a barrier) and "lazy" (no sync is a barrier) bracket reality. The trace records each sync's kind and whether the CPU then read PE_ISR / PE_TOKEN or wrote PE_ISR before the next sync (`obs`). That access is a proxy: it shows the CPU looked, not that it depended on the rendering being done. In these programs every sync is observed, so `obs` equals strict.
  - `lazy` also assumes the texture memory a window samples does not change until the window is rendered. With early acknowledgement the CPU could break that (section 1, point 5).
  - The ARM's binning memory is assumed unlimited, so a window can hold a whole frame.
- **The indirect pipeline depth is a guess.** `dep_lat` = 4 clocks from an indirect texel to its dependent address is optimistic; Table 12b gives the penalty at 12, 24 and 40 clocks.
- **The functional cache sweep** (Tables 4 and 5) runs the default config's windows and flushes on invalidates. An EFB copy to a texture drops the lines it overwrote and makes them compulsory again (as the timed model does); before this was added, fbo counted no compulsory misses at all.
- **TMEM.**
  - Preloaded (TMEM) textures are fetched like RAM textures, from their own address space. None of the programs uses them.
  - TLUT and preload bytes are counted (`pre_kb`) but not timed.
  - Palette reads (CI formats) are assumed to come from an on-chip TLUT store.
- **Five frames a program.** Each program is measured over five frames after one warm-up frame. These are steady scenes; scene changes and texture uploads are not covered.

## 7. Files

- `fpga/study/gxs.h`, `gxs_frame.cpp`: trace frames, config, statistics.
- `fpga/study/gxs_mem.h`, `gxs_mem.cpp`: the DDR3 and SDRAM models.
- `fpga/study/gxs_sim.h`, `gxs_sim.cpp`: cache, tile streams (HSR batches, synthetic indirect), windows, the engine loop with the texture queue, FB loads, stores and copies.
- `fpga/study/gxs_main.cpp`: command line, presets, CSV output, functional cache sweep, `--check` invariants.
- `fpga/study/gxs_test.cpp`: `--selftest`, the memory and cache models against hand-computed timings, copy and clear rectangles, the indirect groups of unshaded pixels.
- `fpga/study/programs.txt`, `trace_all.sh`, `run_study.sh`, `study_report.py`: the runs behind this document.
- `fpga/study/CMakeLists.txt`: target `gx_study`, and two ctests:
  - `gx_study_selftest` (label `fpga`);
  - `gx_study` (labels `full;fpga`), which traces two cube_tex frames and runs every preset and the cache sweep with `--check`, about 20 s.

`gx_study` options: `--cfg name:k=v,...` (keys in `gxs_cfg_set`, for example `b_sync=0|1|2`, `cmd=0`, `st_slots=n`, `dep_lat=n`), `--preset tex|sys|lat|fb|ind|misc|all`, `--cache`, `--frames n`, `--warm n`, `--check`, `--selftest`. Output is one CSV row per (trace, config), with per-frame averages.
