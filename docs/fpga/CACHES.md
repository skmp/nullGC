# FPGA r0 on a DE10-Nano: caches, command ring and budgets (v0.1)

This sizes the on-chip memories and the DDR3 traffic of the r0 renderer from a retail game's real GX work. The
numbers come from `--gx-profile` (`src/gc/gx/prof/`), run on Rayman 3 (USA) locally. The game's own data is not
in the tree and never will be: only counts are here.

[M] measured in nullGC, [D] derived from [M] numbers, [E] estimated (not measured anywhere), [U] unverified.
Nothing here has run on hardware.

## 1. Answers

| What | Chosen | Why (data) |
|---|---|---|
| EFB | **bin on A9 core1, 32x32 tiles, 2 tile buffers (colour + z, 4 B a pixel), 16 KB** | an EFB tile cache does not fit: 1.4-3.1 GB/s at any size up to 256 KB (5.1). Binned: 206 MB/s (5.2) |
| texture L1 | **32 KB, 2-way, 32-byte lines, 8 banks** | the knee in binned order: 16 to 32 KB saves 67-93 MB/s, 32 to 64 KB 41-59, 64 to 128 KB 16-25 (6) |
| TLUT | 8 KB on chip, 4 copies (8 reads a clock: 2 bilinear CI pixels) | the game loads no TLUT in any window; sized by the 256-entry palettes (7) |
| ring | packed setup packets, 40 B header + 12 B a plane, 148 B a triangle on average | 74-126 MB/s written once, x1.8-2.2 read back with 32x32 bins (8) |
| M10K | 104 of 553, plus FIFOs | section 7 |
| fill | **2 px/clk (a sampler each) plus a 4 px/clk flat-colour path** at 100 MHz | with texture clocks: 78-84% busy mean, 99% on the worst frame; 2 px/clk alone 104-110%, 1 px/clk 198-208% (10) |
| DDR3 port | 0.49-0.59 GB/s mean, 0.77-0.87 GB/s worst frames (binned) | 38-59% of 1.0-1.3 GB/s usable (9) |
| A9 core1 | 45-66% busy mean, about 105% on the worst frame [E] | section 11 |

The r0 as first sketched (immediate mode: setup packets in order, an EFB tile cache in M10K) does not fit this
game. The EFB is the problem, not the textures. Untextured pixels written: 1.73 M a frame, constant, 6.0x 640x448;
4.9x with a dst read, 1.0x with z compare. The overdraw is 8, and every pass streams the whole EFB through any
cache that fits in M10K. Binning, as COMMANDS.md already specifies for clipper-rtl-lite (segments, tile lists,
32x32 tiles), cuts the EFB traffic by about 8x (against a 16x16 64 KB cache). The fill rate is short by itself,
cache or not.

## 2. The r0 split

- A9 core 0: the Gekko JIT.
- A9 core 1: the GX FIFO and display lists, the vertex loader, the XF (T&L in NEON f32, not bit exact), clip,
  cull, triangle setup (vertices snapped to 1/16 px, edges from the snapped ints), and binning into per-tile
  lists. It writes setup packets, tile lists and state to the command ring in DDR3.
- FPGA (100 MHz): reads the ring on one 128-bit F2SDRAM port (about 1.6 GB/s peak, 1.0-1.3 usable assumed;
  the DDR3 is 3.2 GB/s peak, shared with both A9s), rasterizes a tile at a time, TEV, PE, EFB copies, VI scan out.
- Caches are r0 quality: fast, small, good enough, not GC exact. Coherence is conservative (section 12).

## 3. What was run

- `nullGC_headless --cpu jit --gx-profile out.txt --gx-profile-from F --gx-profile-to G` (sw backend, inline).
  Profiling serializes the sw renderer, turns its fast paths off and draws a triangle at a time (the FPGA's
  order). Field CRCs are the same with and without it (ctests `hb_*_prof`).
- Every model runs on every pixel of the window: 144 EFB cache configs, 3 binned EFBs, 15 texture L1 configs in
  triangle order and the same 15 in binned order.
- Input scripts drive the pads; screenshots for navigation stayed outside the tree.
- Scenes, 600-850 VI fields each (fields counted from boot, 1 field a frame):

| Scene | Fields | What is drawn |
|---|---|---|
| menu | 2000-2700 | menu |
| L1a | 2950-3600 | level 1, segment a; has the heaviest frame |
| L1b | 3600-4300 | level 1, segment b |
| L1c | 4300-4900 | level 1, segment c |
| L1d | 4900-5500 | level 1, segment d |
| L1e | 5500-6100 | level 1, segment e |
| L1f | 6100-6950 | level 1, segment f |

**Frame rate [M]:** every field in every window shows a new image (the field CRC changes each field) and each
frame ends with one EFB to XFB copy of 640x448: the game runs at **59.94 fps** in all scenes, menu included.
The profiler's frame count gives the same (59.84-59.94 fps; the difference is a cut frame at the window edges).
This is the rate under nullGC's timing; whether the console drops frames here is [U].

## 4. Workload per frame [M]

Means (max frame in brackets).

| | menu | L1a | L1b | L1c | L1d | L1e | L1f |
|---|---|---|---|---|---|---|---|
| draws | 123 | 259 (456) | 166 (361) | 156 (305) | 138 (361) | 163 (348) | 146 (334) |
| vertices | 494 | 53.6k (82.5k) | 38.6k (70.4k) | 37.1k (53.4k) | 37.9k (70.4k) | 41.0k (70.5k) | 38.3k (70.4k) |
| vertex bytes | 9.8 KB | 498 KB | 357 KB | 342 KB | 348 KB | 379 KB | 353 KB |
| triangles in | 247 | 44.0k (68.8k) | 31.2k | 30.0k | 30.7k | 33.4k | 31.1k |
| rejected / culled / clipped | 4% / 0 / 0 | 28% / 40% / 0.5% | 41% / 31% / 0.6% | 41% / 30% / 0.5% | 45% / 28% / 0.5% | 40% / 31% / 0.6% | 41% / 30% / 0.5% |
| triangles out (setup) | 237 | 14.1k (25.3k) | 8.8k (19.3k) | 8.6k (16.7k) | 8.4k (19.3k) | 9.7k (19.3k) | 8.8k (19.3k) |
| px rasterized | 0.91 M | 2.86 M (3.27 M) | 2.71 M (3.22 M) | 2.69 M (3.03 M) | 2.74 M (3.22 M) | 2.74 M (3.24 M) | 2.68 M (3.22 M) |
| px written (colour or z) | 0.91 M | 2.30 M | 2.30 M | 2.33 M | 2.31 M | 2.34 M | 2.29 M |
| overdraw (written / 640x448) | 3.2 | 8.0 | 8.0 | 8.1 | 8.1 | 8.2 | 8.0 |
| px w/o a texture stage (rasterized = written) | 0.29 M | 1.73 M | 1.72 M | 1.72 M | 1.72 M | 1.72 M | 1.72 M |
| early z kill / alpha kill | 0 / 0 | 15.6% / 1.5% | 12.4% / 1.0% | 11.1% / 0.8% | 13.3% / 0.7% | 12.4% / 1.0% | 12.4% / 0.9% |
| tex samples (px) | 0.62 M | 1.11 M | 1.09 M | 1.11 M | 1.09 M | 1.13 M | 1.06 M |
| tex unique bytes | 1.10 MB | 187 KB | 153 KB | 141 KB | 114 KB | 132 KB | 120 KB |
| bp writes | 2.8k | 4.1k | 2.7k | 2.5k | 2.2k | 2.5k | 2.3k |

Mix over L1c (the others are within a few %): 95% of draws unlit, 1 colour channel; 1 texgen 60%, 2 texgens 34%;
no projective texgens; samples 59% CMPR, 41% RGBA8, all bilinear (4 taps); blend on 39% of draws; z test 91%;
fog 74% of draws; 97% of draws write RGBA6 with the alpha update off. Vertices are 8-12 bytes (16-bit indices).
No EFB to texture copies, TLUT loads, preloads or CPU EFB peeks/pokes in any window. 6 draw done / token
fences a frame, all after the XFB copy: one binning segment a frame.

## 5. EFB

### 5.1 An EFB tile cache (immediate mode) [M]

Colour and z lines of 4 B a pixel, LRU, a line fetched whole, written back as the 32-byte bursts that have a
dirty pixel. fclr: per-tile fast clear flags. nofetch: write allocate without a fetch; a write with a channel
masked (RGBA6 kept as 4 bytes, so a masked channel is a byte enable) makes pixels dirty, not valid. A tile's
colour and z lines sit in neighbouring sets. A clear with a channel masked (here: colour on, alpha off, RGBA6)
leaves the tile pending with its other bytes in DDR3: a miss on it needs no fetch, a read of it fetches the line.
DDR3 MB/s mean, 2-way, fclr + nofetch:

| tile | 32 KB | 64 KB | 128 KB | 256 KB |
|---|---|---|---|---|
| 8x8, L1a / L1c | 1640 / 1588 | 1556 / 1531 | 1480 / 1472 | 1411 / 1408 |
| 16x16, L1a / L1c | 1949 / 1820 | 1751 / 1688 | 1596 / 1575 | 1490 / 1476 |
| 32x32, L1a / L1c | 2506 / 2251 | 2303 / 2104 | 1896 / 1828 | 1664 / 1623 |
| 16x16, menu | 526 | 523 | 518 | 508 |

- No knee: 8x the size saves 11-24%. Without fclr and nofetch, +32-35%.
- Ways: at 8x8 and 16x16, 1-way and 4-way are within 6% of 2-way. At 32x32 32 KB (8 lines) 1-way is 19-24%
  worse; 4-way is up to 7% better than 2-way (32x32 64 KB).
- Colour reads are 1.5-1.6 M px a frame; 1.3-1.4 M of them are untextured px with a dst read (4.9x 640x448),
  0.75-0.86 M need the dst alpha byte. A cache can't hold them: the passes cover the screen, a frame's EFB is
  2.3 MB, M10K is 0.55 MB.

### 5.2 Binned [M]

Each 32x32 tile loaded once a segment (a pending full clear loads nothing), drawn, stored once; z not stored
when the copy clears it (ZDEAD, COMMANDS.md 9.4). **206 MB/s in every scene, menu included** (3.44 MB a frame,
3 x 1.15 MB of colour). The copy's clear keeps alpha (alpha update off, RGBA6), so every tile starts with a
partial clear pending; the blended passes read the dst alpha byte (0.75-0.86 M px a frame), so the colour line is
fetched; then it is stored, and the XFB copy reads it back. Tile size doesn't change it (8, 16 and 32 the same)
since the segment is the frame.

A copy that reads the tile buffer as the tile is stored (the XFB copy closes the segment) saves the copy read
(69 MB/s), leaving 137 MB/s [D]; not modelled. The fetch and the store stay while the game keeps alpha across the clear. Only a
game whose clears cover every channel needs neither: its binned EFB can go down to about 0.

**Choice:** binning, 32x32 tiles as COMMANDS.md, 2 tile buffers (one drawing, one loading/storing) of colour +
z at 4 B a pixel: 16 KB, 16 M10K. A plane of a buffer is 4 M10K at x32, banked by pixel column mod 4: the flat
path's 4 px/clk read-modify-write gets a read and a write port in each bank.

## 6. Texture L1 [M]

32-byte lines (one GX block) of guest RAM, LRU, invalidated whole at every TEX_INVAL, EFB copy, TLUT load and
preload (2 a frame here). Two orders: the triangles' (immediate mode), and binned. Binned: the segment's line
accesses are logged with their 32x32 bin and replayed bin by bin at the segment end; the model invalidates
wherever the invalidate epoch changes between accesses. Hit % and DDR3 MB/s mean (max frame), 2-way:

| binned | 8 KB | 16 KB | 32 KB | 64 KB | 128 KB |
|---|---|---|---|---|---|
| L1a | 83.1% 324 (489) | 89.7% 198 (322) | 94.5% 105 (183) | 97.6% 46 (83) | 98.9% 21 (37) |
| L1c | 86.9% 244 (498) | 92.3% 143 (323) | 96.0% 74 (184) | 98.2% 32 (89) | 99.2% 14 (39) |
| L1d | 87.0% 231 (416) | 92.5% 135 (265) | 96.2% 68 (145) | 98.5% 27 (64) | 99.3% 11 (28) |
| menu | 87.5% 173 | 88.1% 165 | 88.3% 162 | 91.0% 124 | 95.1% 68 |

| immediate | 8 KB | 16 KB | 32 KB | 64 KB | 128 KB |
|---|---|---|---|---|---|
| L1a | 84.8% 291 (435) | 91.0% 173 (274) | 95.6% 84 (137) | 98.1% 36 (66) | 99.2% 16 (29) |
| L1c | 88.0% 223 (451) | 93.1% 128 (279) | 96.6% 63 (142) | 98.5% 28 (70) | 99.3% 12 (30) |
| L1d | 88.1% 212 (383) | 93.2% 122 (238) | 96.7% 59 (129) | 98.7% 23 (57) | 99.5% 9 (25) |
| menu | 87.8% 168 | 88.7% 156 | 88.9% 153 | 89.7% 143 | 90.6% 129 |

- Binned order costs 15-25% more at 32 KB in the level (texels shared across bins are fetched again), 6% in
  the menu. The knee doesn't move: per M10K, the 16 to 32 KB step saves 4.2-5.8 MB/s, 32 to 64 KB 1.3-1.8,
  64 to 128 KB 0.25-0.4. 32 KB is the knee. It agrees with TEXTURE_STUDY.md (homebrew: 32 KB).
- Ways (binned): 1, 2 and 4 within 8% of each other at 16 and 32 KB; at 64-128 KB direct mapped costs up to
  43% more (8 MB/s at most); at 8 KB it thrashes in the menu (739 MB/s). 2-way, also for other games'
  two-texture draws.
- The menu streams 1.1 MB of unique RGBA8 texels a frame: under 64 KB no size helps it; 162 MB/s is cheap.
- Invalidates: 2 a frame, both at segment ends (none between the draws of a segment), so binned replay needs no
  per-tile invalidate here; the profiler counts the ones that would.
- Banks: 4 banks by line address bits 0-1, one pixel a clock: 0.17-0.18 extra clocks a sample (bilinear, 4
  taps). 8 banks by bits 0-2, the two pixels of a quad row sampled in lock step: 0.09-0.13 a sample.

**Choice:** 32 KB, 2-way, 32-byte lines, 8 banks of 4 KB (2 px/clk, a sampler a pipe), tags banked with the
data: 32 M10K + 8.

## 7. M10K budget [D]

M10K: 8 Kbit of data in the x8/x16/x32 modes (BOARD.md 7), so 1 KB a block.

| Memory | Size | M10K |
|---|---|---|
| tile buffers, 32x32, colour + z, 2 | 16 KB | 16 |
| per-tile state (340 tiles x 2 planes: pending clear, full / partial, clear value index) + a 4-entry clear value table a plane | < 1 KB | 1 |
| texture L1 data, 8 banks | 32 KB | 32 |
| texture L1 tags (1024 lines, about 20 bits), a block a bank | 2.5 KB | 8 |
| texture miss queue, line return buffers (64 deep) | 2 KB | 2 |
| TLUT, 4096 entries x 16 bit, 4 copies (2 reads a copy a clock) | 32 KB | 32 |
| ring / prim record prefetch | 4 KB | 4 |
| state store (4 slots, COMMANDS.md 5.5) | 3.2 KB | 4 |
| copy ring (COMMANDS.md 7.3) | 2 KB | 2 |
| VI scan-out line buffers | 2.5 KB | 3 |
| total | | **104** (19%) |

Plus the MiSTer framework's share (BOARD.md 4.3, unknown) and the FIFOs between units. A 64 KB texture L1
(+32) would save another 41-59 MB/s (binned) and still leave over 400 blocks; take it if the framework leaves room.
The TLUT holds 4096 entries: CI14x2 (16K entries) is not supported in r0. A clear-value index per tile lets a
second clear with another value land before the first is loaded; when the table is full, the oldest value's
tiles are materialized first [E].
The immediate-mode alternative (8x8, 256 KB, 2-way + valid/dirty bits) is 272 M10K for 1.4 GB/s.

## 8. The command ring

Packed setup packet, rounded to 16 bytes (the port width) [D]:

| Bytes | Field |
|---|---|
| 0-3 | type, flags (back facing, late z, fog), state slot, plane mask |
| 4-9 | bbox x0 x1 y0 y1, 12 bits each |
| 10-39 | 3 edges, A B C each, from the 1/16 px snapped ints (widths: COMMANDS.md 6.8) |
| 40+ | planes, 12 B each (value at the bbox origin, d/dx, d/dy): z (with z compare or fog), r g b a of each raster colour, s t (+ q when projective) of each texcoord, 1/w when texcoords are perspective |

- [M] 148 B a triangle in the game (112 in the menu); the worst case (2 colours, 8 projective texcoords) is 448.
- State: 4 B a BP write in the ring: under 1 MB/s.
- Binned: the packet is written once by the A9 (74-126 MB/s mean, 227 at the max frame) and read once per
  tile it touches. Tiles a triangle out [M]: 32x32 bbox 1.8-2.2 (tiles with covered pixels: 1.8-2.0); 16x16
  bbox 3.8-5.0; 64x64 bbox 1.2-1.3. Plus a 4 B list entry a tile, which the FPGA reads too: 4-6 MB/s.
- Arena: the largest frame's packets are 3.8 MB (L1a; 2.5-2.9 MB in the other segments) plus 143 KB of tile
  lists, so a set is 4 MB and the two sets (13.3) 8 MB of DDR3.
- 23-33% of the setup packets cover no pixel (tiny or off the scissor); core1 could drop the bbox-empty ones.

## 9. DDR3 budget per scene [M, D]

FPGA port, binned 32x32, texture L1 32 KB 2-way in binned order, MB/s mean. "Worst" adds the max frame of each
line (they are not all in one frame, so it is an upper bound).

| | menu | L1a | L1b | L1c | L1d | L1e | L1f |
|---|---|---|---|---|---|---|---|
| ring read (packets x tiles) | 15 | 222 | 168 | 162 | 161 | 176 | 166 |
| tile lists (4 B a bbox tile) | 0.5 | 6.0 | 4.5 | 4.4 | 4.4 | 4.8 | 4.5 |
| BP state | 1 | 1 | 1 | 1 | 1 | 1 | 1 |
| EFB tiles (loads + stores + copy reads) | 206 | 206 | 206 | 206 | 206 | 206 | 206 |
| texture L1 fills | 162 | 105 | 80 | 75 | 68 | 83 | 73 |
| TLUT / preload | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| EFB copy writes (XFB) | 34 | 34 | 34 | 34 | 34 | 34 | 34 |
| VI scan out | 17 | 17 | 17 | 17 | 17 | 17 | 17 |
| **total** | **436** | **591** | **510** | **499** | **491** | **522** | **501** |
| worst | 438 | 869 | 837 | 766 | 803 | 808 | 823 |
| of 1.0 / 1.3 GB/s, mean | 44% / 34% | 59% / 45% | 51% / 39% | 50% / 38% | 49% / 38% | 52% / 40% | 50% / 39% |
| immediate mode instead (16x16 64 KB EFB cache, 16 KB tex) | 733 | 2102 | 1945 | 1945 | 1942 | 1972 | 1931 |

Off the port, on the same DDR3: the A9 writes the ring once (2-126 MB/s), reads 10-500 KB of vertex data a
frame (at most 30 MB/s), plus the Gekko JIT's own traffic and the cache cleans [U].

## 10. Fill rate [M, D]

The FPGA's busy time per frame at 100 MHz (clocks x fps / 1e8). The profiler counts clocks per quad: a pixel
costs max(1, its sample clocks), a sample a clock plus the bank conflicts of its footprint; a covered pixel that
early z kills costs 1. Textured pixels that pass early z take 1.6 samples each (34% of draws use 2 texgens).
2 px/clk: a sampler a pipe, the two pixels of a quad row in lock step on the 8-bank L1. Flat: quads with no
texture stage at 4 px/clk (1 clock a quad). Texture misses and DDR3 latency are not in it.

| | menu | L1a | L1c | L1d | worst frame (L1a) |
|---|---|---|---|---|---|
| px rasterized only, 1 px/clk | 54% | 171% | 161% | 164% | 196% |
| 1 px/clk, a sampler | 61% | 208% | 199% | 201% | 233% |
| 1 px/clk, flat at 4 px/clk | 48% | 131% | 122% | 124% | 156% |
| 2 px/clk, a sampler each | 31% | 110% | 104% | 105% | 124% |
| 2 px/clk, flat at 4 px/clk | 26% | 84% | 78% | 80% | 99% |

- 1 px/clk at 100 MHz is short by 2x. 2 px/clk alone is short by 4-10% on the mean frame.
- 2 px/clk with a sampler a pipe plus the flat path fits the mean frame (78-84%) and just fits the worst one
  (99%): no margin. A second sampler a pipe, or a faster clock (125 MHz: 79% worst), buys it [E].
- Untextured pixels: 1.72-1.73 M a frame, 6.0x 640x448; 4.9x with a dst read, 1.0x with z compare. A flat-colour
  path (no texture, colour from the rasterized colour, blend in the tile buffer) at 4 px/clk is cheap in a tile
  engine: the tile buffer row is 32 px wide, banked by x mod 4 (5.2).
- At 2 px/clk the memories need twice the ports of 1 px/clk: the TLUT 4 copies (7), the texture L1 8 banks (6).
- With binning, raster time and core1 time overlap only across frames (one segment a frame, it closes at the
  XFB copy): the FPGA has one frame time per frame, so it has to fit under 100% on its own.

## 11. A9 core1 vertex budget

**x86 sanity number [M]** (not an A9 number): nullGC's own XF (bit exact, scalar, in a profiling run) takes
200-226 ns a vertex in the level on this host (a 3.8 GHz x86-64, 760-860 clocks), 247-276 ns a triangle in; its
triangle setup 151-169 ns a triangle out. In the menu, 264 ns a vertex. These are upper bounds: the 177 cache
models pollute the host caches between draws and 7 runs shared the host. The A9 path has to be a NEON rewrite,
not this code.

**A9 estimate [E]** from operation counts, Cortex-A9 at 800 MHz (13.35 M clocks a frame at 59.94 fps). The A9's
NEON is 64 bits wide: a 4-lane f32 op issues in 2 clocks, multiply-accumulate latency is long, so 4 vertices
go through together.

| Per | Work | Clocks |
|---|---|---|
| vertex | 3-4 16-bit indices to array addresses, loads, dequantize (6 ops); 3x4 position matrix (3 q MAC); projection (6 params) and clip codes (7); 1/w (reciprocal estimate + 2 Newton steps), viewport, snap to 1/16 px (8); 1-2 texgens (6-10); colour (3); store (4); about 50 NEON ops + 15 integer, plus about 20 clocks of memory stalls on the vertex arrays | 100 (80-150) |
| vertex, lit (5% of draws) | + per light: dot, clamp, attenuation | + 40 |
| triangle in | assembly, reject (outcode AND), cull (area from snapped ints) | 18 |
| triangle out | edges and bbox from ints (25), 1/area, 9 planes in 3 groups of 4 lanes (48), 1/w scaling (6), packing and 148 B of stores (15), clipping (0.5% of triangles) | 120 (100-180) |
| bin entry | 32x32 bbox tiles, a 4 B list entry each, chunk handling (2.1 a triangle) | 15 |
| FIFO | 1 a vertex byte, 20 a BP/XF write | |

| Scene | vertices | setup | other | total | of 13.35 M |
|---|---|---|---|---|---|
| menu | 0.05 M | 0.03 M | 0.1 M | 0.2 M | 1% |
| L1c mean | 3.7 M | 1.0 M | 1.2 M | 6.0 M | 45% (59% at 150 a vertex) |
| L1a mean | 5.4 M | 1.7 M | 1.7 M | 8.8 M | 66% (86%) |
| L1c max frame | 5.3 M | 2.0 M | 2.0 M | 9.3 M | 69% (89%) |
| L1a max frame (82k vertices, 25k triangles out) | 8.3 M | 3.0 M | 2.8 M | 14.1 M | 105% (136%) |

The mean fits; the worst frames don't, by up to a third. The XF is 60% of it. 41% of the triangles in are
rejected whole and 30% culled: a per-draw bounding test (skip the draw before the XF) or culling before the
attributes are transformed (position first, the rest only for surviving vertices) are the levers. Measure on
the board first (13).

## 12. Coherence

F2SDRAM is not coherent with the A9 L1/L2 (BOARD.md 6.4, COMMANDS.md 12.2).

- **Guest DC flushes.** A game flushes textures and vertex arrays (`dcbf` / `dcbst`) before GX uses them. The
  JIT on core0 turns them into A9 cleans of the same range (L1 by MVA to PoC, then the PL310 by PA), so the
  data is in DDR3 before the FIFO reaches the draw. COMMANDS.md 12.2's epoch (clean on first use after a
  TEX_INVAL or a sync) stays as the safety net for games that skip the flush. The profiler doesn't count
  `dcbf` / `dcbst` yet (13).
- **EFB copies.** The FPGA writes guest RAM (here only the XFB, 573 KB a frame). Before core0 may read the
  range, core1 invalidates it in the A9 caches (after the fence covering the copy); before the copy, clean and
  invalidate it so no dirty line lands on top of the FPGA's data. The FPGA's texture L1 is invalidated at every
  copy (conservative; 2 invalidates a frame here cost nothing measurable).
- **Prefetch hints from core1.** Core1 knows each draw's texture addresses (the BP TEX registers) a whole
  segment before the FPGA samples them. A ring command "lines a..b of map n" can start the texture queue
  early, and core1 can `PLD` the vertex arrays and the next display list. The texture L1 holds 32 KB against
  114-187 KB of unique texels a frame, so this is about latency, not capacity.
- The ring, lists and fence words: non-cacheable or cleaned before the doorbell (COMMANDS.md 12.2).

## 13. Risks and what to measure next

1. **Fill rate** (10). 1 px/clk at 100 MHz runs at 198-233% with texture clocks. 2 px/clk with a sampler a
   pipe plus a 4 px/clk flat path runs at 78-84%, 99% on the worst frame: decide the margin (a second sampler a
   pipe, or the clock) before the RTL is laid out.
2. **Core1** (11). The estimate's worst frames are over budget. Record the game's vertex streams (formats,
   counts) and time a NEON XF on the board.
3. **Binning latency.** One segment a frame: the FPGA draws frame N while core1 builds N+1. Two arena sets
   (COMMANDS.md 7.2) of 4 MB each (8), one more frame of latency.
4. **DDR3** (BOARD.md 8.2): latency, and the port's real throughput next to the JIT and Linux. 0.5-0.87 GB/s
   is comfortable only if the 1.0 GB/s assumption holds under contention.
5. **One game.** One level and a menu. Render-to-texture games (EFB to texture copies, mid-frame fences close
   segments), CI textures with TLUT loads and CPU EFB access are not in this data. Run the profiler on more.
6. **Cache cleans.** Count `dcbf` / `dcbst` / `dcbi` per frame and their bytes; time range cleans on the A9.
7. **Model limits.** The texture model counts the sw sampler's taps as 32-byte line accesses (no latency, no
   queue). Its binned order replays a segment's lines bin by bin (32x32, bins in raster order, accesses in stream
   order within a bin), and invalidates wherever the invalidate epoch changes. The EFB models see the pixels in
   the sw renderer's order, one triangle at a time, tile by tile within it. Fences, copies and peek/poke close a
   segment; TMEM loads don't (none here). ZDEAD takes the clear's rect as the whole EFB. Validity is per pixel, so
   any colour read of a partly cleared line fetches it, even one that needs only RGB. The binned model writes back
   every dirty byte of a tile (no colour-store elision). The fill clocks have no texture miss latency and keep
   the quad's rows in lock step.

## 14. Running it

    nullGC_headless --cpu jit --disc image --input pads.txt --gx-profile out.txt --gx-profile-from F --gx-profile-to G

The report has the per-frame table, a summary of every counter (mean, p95, max, per second), the mixes, every
EFB and texture config (texture in both orders), the budget at the reference configs (EFB 16x16 64 KB 2-way,
texture 16 KB 2-way), the fill clocks, the binned alternative and the host XF / setup times. A run costs about 1 s a profiled field on this host.
