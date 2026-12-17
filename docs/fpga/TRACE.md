# Software renderer trace (`--gx-trace`)

The trace records what the software renderer (`src/gc/gx/sw/`) did, in the order it did it. It is the input to the FPGA texture traffic study and to models of the tile engine.

For every draw the trace holds the render state, the tiles and triangles in rasterization order, every 2x2 quad with its pixel masks, and every texture sample the TEV made for the quad. For each sample it records the source byte address of every texel read: all bilinear taps, both mip levels for trilinear filtering, and a mark on indirect and dependent fetches. It also records EFB copies, clears, TMEM loads, texture invalidations, draw-done/token syncs, CPU EFB peeks and pokes, and resets.

Tracing never changes a pixel: frame CRCs are the same with and without it (the `gx_trace` ctest checks this). When tracing is off, the renderer pays one predictable branch per quad. Timing on `3D_sample3` (31 fields, inline GX, gcc, user CPU time over 6 runs on a loaded machine) gave a median of 4.76 s for the unmodified tree and 4.46 s with the hooks compiled in, which is within noise. With tracing on, the same run took about 15% longer and wrote 234 MB.

## Use

```
nullGC_headless --gx-inline --frames 31 --gx-trace out.gxt [--gx-trace-frames skip:count] game.dol
gxt_stat out.gxt [--check]
```

- `--gx-trace file` writes the trace. Only the `sw` backend (and `sw+webgpu`, which runs it) writes a trace. It traces the serial rasterizer: `--gx-trace` turns off the deferred tile-parallel queue (`--gx-sw-threads`).
- `--gx-trace-frames skip:count` counts frames as XFB copies. Recording starts after `skip` XFB copies and stops after `count` more (0 means to the end). The XFB copy that ends the last recorded frame is in the trace. The render state is written again when recording starts, but the EFB contents at that point are not in the trace.
- Use `--gx-inline` for a reproducible trace. The threaded GX consumer should give the same records (it gives the same frames), but this has not been checked.
- `gxt_stat` (built in `fpga/trace/`) prints per-frame counts and checks that the file is consistent. `--check` makes it exit with 1 on any problem.

Sizes: homebrew 3D demos write about 4 to 8 MB per frame. A fully textured 640x480 frame has about 100,000 quads.

## Reader library

`fpga/trace/gxt_read.h` and `gxt_read.cpp` are plain C++ with no emulator code. The only include they need is the format header `src/gc/gx/sw/sw_trace_fmt.h`. The CMake target is `gxt_read`.

```
gxt_file f;
gxt_open(&f, "out.gxt");
gxt_rec r;
while (gxt_next(&f, &r))
	switch (r.type) { case GXT_QUAD: gxt_quad_dec(&r, &q); ... }
gxt_close(&f);
```

There is one decoder per record type (`gxt_state_dec`, `gxt_quad_dec`, `gxt_fetch_dec`, ...). Each one returns false if the payload is malformed. `gxt_state_overwrite` classifies a state as "overwrite only", which is the polly2-style batch where the visible pixel of the whole batch can be found before shading (see below). `gxt_blk_bytes`, `gxt_blk_wl` and `gxt_blk_hl` give the texture block geometry.

## File format

The file is a sequence of little-endian 32-bit words.

The file header is 6 words:

| Word | Value |
|---|---|
| 0 | `GXT_MAGIC` 0x5458474E ("NGXT" as bytes) |
| 1 | `GXT_VERSION` (1) |
| 2, 3 | EFB width, height (640, 528) |
| 4 | tile size (32) |
| 5 | 0 |

Records follow. Each record is a header word, `type | payload_words << 8`, followed by its payload. Readers must skip types they do not know. New fields are only ever appended to a payload, so a reader must accept a payload longer than it expects.

### Record order

```
RESET                      (gc reset, also at the start)
STATE                      (before a DRAW when the state changed)
DRAW
  TILE                     (per bin batch: tiles in index order)
    PRIM                   (the tile's triangles in submission order)
      QUAD                 (the triangle's covered quads, row by row)
        FETCH x nfetch     (the quad's texture samples, in TEV call order)
COPY / PRELOAD / TLUT / INVAL / SYNC / EFB / PE   (in command stream order between draws)
END                        (when the emulator exits normally)
```

Within a draw, the renderer bins up to 256 triangles at a time (a "batch") into 32x32 tiles. It then runs the tiles in index order (row-major, 20 tiles per row), and within a tile it runs the triangles in submission order. A draw with more than 256 triangles therefore visits the same tile once per batch. The per-pixel result is identical to submission order. Any FPGA order that keeps per-pixel submission order is equivalent.

### Types

All fields are 32-bit words unless a bit range is given.

**1 STATE**: the render state for the following draws.

| Word | Content |
|---|---|
| 0 | state id (increments, 1-based) |
| 1 | snapshot sequence number |
| 2-13 | raw BP registers: GENMODE, PE_CTRL, ZMODE, BLEND, CONST_ALPHA, ALPHA_TEST, ZTEX1, FIELD_MASK, FOG0+3 (fog type), SCISSOR_TL, SCISSOR_BR, SCISSOR_OFS |
| 14 | flags `GXT_S_*`, see below |
| 15 | bits 0-2 z compare function, 4-6 EFB pixel format, 8-12 TEV stages (1-16), 13-15 indirect stages, 16-20 `nslot` |
| 16 .. 16+nslot-1 | the fetch plan, one word per slot: bits 0-3 stage index, 4 indirect stage, 5 dependent, 8-10 texture map, 12-14 texcoord, 16-17 indirect stage the offset comes from (`bt`) |
| next | map mask (bit m: map m is used by a slot) |
| then | for each map in the mask, 7 words: (fmt bits 0-3, usable bit 4, TMEM bit 5, levels bits 8-12), (width bits 0-15, height bits 16-31), source address a (RAM, or TMEM even), b (TMEM odd), TLUT (TMEM byte address bits 0-19, TLUT format bits 20-21; CI formats only), TX_MODE0, TX_MODE1 |

State flags:

| Flag | Bit | Meaning |
|---|---|---|
| `ZEN` | 0x1 | z test on |
| `ZUPD` | 0x2 | z write on |
| `EARLY` | 0x4 | z before texturing (`zcomploc`, PE_CTRL bit 6) |
| `BLEND` | 0x8 | blending |
| `LOGIC` | 0x10 | logic op |
| `SUB` | 0x20 | no longer written (the subtract bit does nothing on a wii) |
| `CUPD` | 0x40 | colour update |
| `AUPD` | 0x80 | alpha update |
| `DSTA` | 0x100 | destination (constant) alpha |
| `DITHER` | 0x200 | dither |
| `FOG` | 0x400 | fog |
| `AKILL` | 0x800 | the alpha test can reject pixels (it is not always-pass) |
| `ZTEX` | 0x1000 | z texture |

The fetch plan lists the `tex_sample` calls the TEV makes for every shaded quad, in call order. First come the indirect stages (`nind` of them, each sampled even when no TEV stage uses it). Then come the TEV stages that have a texture enabled. A slot is "dependent" when its coordinates depend on an indirect texel: either the stage adds an offset from an indirect stage that exists (`bt < nind`, matrix 1-3 or the dynamic S/T matrices), or it uses "add previous" chained from such a stage. A dependent fetch cannot be issued until the indirect fetch it depends on has returned. This is the GX equivalent of polly2's VQ codebook fetch.

**2 DRAW**: word 0 draw id (counts the recorded draws, 1-based), 1 state id, 2 triangles submitted.

**3 TILE**: word 0 tile index (x = idx % 20, y = idx / 20, times 32), 1 triangles in this tile's list for this batch, 2 batch index within the draw.

**4 PRIM**: word 0 triangle id within the draw (index among the triangles that survived setup), 1 bbox top left inside the tile (x bits 0-15, y bits 16-31), 2 bottom right (inclusive; x0 > x1 means the triangle's bbox misses the tile pixels), 3 doubled area in edge units (1/144 pixel; the sum of the three edge values).

**5 QUAD**: one 2x2 quad with at least one covered pixel. Pixel i is (x + (i & 1), y + (i >> 1)).

| Word | Content |
|---|---|
| 0 | x bits 0-15, y bits 16-31 (both even) |
| 1 | bits 0-3 covered; 4-7 after the field (interlace line) mask; 8-11 after early z: the pixels textured and shaded (0: the TEV did not run, no fetches); 12-15 after the alpha test; 16-19 written to the EFB (after late z); 24-28 `nfetch` |

The masks are nested: each one is a subset of the one before it. With early z off, bits 8-11 equal bits 4-7 (all field-passing pixels are shaded), and late z is applied between bits 12-15 and 16-19. With early z on, the z test and z write happen before shading. A pixel the alpha test kills later still wrote z, as on hardware.

**6 FETCH**: one texture sample of the preceding quad. `nfetch` of them follow each QUAD.

| Word | Content |
|---|---|
| 0 | bits 0-4 slot (index into the state's fetch plan), 5-7 map, 8-11 pixel mask (a TEV stage: the quad's shaded pixels; an indirect stage: 15), 12-15 base mip level l0, 16-23 flags `GXT_F_*`, 24-27 texture format |
| 1.. | tap addresses: for each pixel in the mask, the level l0 taps, then (trilinear only) the level l0+1 taps. Bilinear taps are in the order (s0,t0) (s1,t0) (s0,t1) (s1,t1). Taps per pixel = (LIN ? 4 : 1) x (TRI ? 2 : 1). |

Fetch flags:

| Flag | Bit | Meaning |
|---|---|---|
| `LIN` | 0x1 | bilinear: 4 taps per level, else 1 (nearest) |
| `TRI` | 0x2 | two levels, l0 and l0 + 1 |
| `TMEM` | 0x4 | the addresses are TMEM byte addresses (a preloaded map), else guest physical RAM |
| `NONE` | 0x8 | no texture (bad format or map), no taps (the TEV reads 0) |
| `IND` | 0x10 | an indirect stage sample |
| `DEP` | 0x20 | a dependent fetch (see STATE) |

A tap address is the byte of the texel inside its block, so the 32-byte block is `addr >> 5`. Texels are 4 bits (I4, CI4: the byte holding the nibble), 8 bits (I8, IA4, CI8) or 16 bits (IA8, RGB565, RGB5A3, CI14X2). The exceptions are:

- **RGBA8**: blocks are 64 bytes in RAM. The address is the texel's A/R byte in the first 32 bytes, and its G/B byte is 32 bytes later. A RGBA8 texel therefore touches two 32-byte lines. In TMEM, the G/B half is at the same offset from the map's odd address (`b`).
- **CMPR**: the 8x8 block of 32 bytes is four 4x4 sub-blocks of 8 bytes. The address is the byte holding the texel's 2-bit index, and the sub-block's colour words are the 4 bytes before it.
- **CI formats**: only the index reads are listed. The palette lookups go to the TLUT in TMEM, which TLUT records load.

The taps are exactly the texels `tex_sample` reads. The same wrap mode, level choice and filter choice code serves both, and the `gx_trace` unit test checks the texel values against the bytes at the tap addresses. The sampler reads only pixels in the mask, but the LOD always comes from all 4 quad coordinates. That is why an indirect stage samples all 4 pixels: their texels go into the coordinates of the TEV stages. Some of its taps therefore belong to pixels outside the quad's shaded mask. Duplicate taps within a quad (neighbouring pixels share texels) are not removed. Coalescing them is the cache model's job.

**7 COPY**: an EFB copy (to XFB or to a texture) and/or a clear.

| Word | Content |
|---|---|
| 0 | frame: XFB copies before this one |
| 1-12 | raw BP: COPY (control), COPY_SRC, COPY_SIZE, COPY_DST, COPY_STRIDE, COPY_YSCALE, CLEAR_AR, CLEAR_GB, CLEAR_Z, PE_CTRL, ZMODE, BLEND |
| 13 | source x bits 0-15, y bits 16-31 |
| 14 | width bits 0-15, height bits 16-31 (a clear rounds the width up to a multiple of 4) |
| 15 | destination byte address |

COPY bit 14 means XFB (else texture), bit 11 means clear, bits 4-6 give the texture format and bit 3 selects red instead of y (see `sw_copy.cpp`). A copy is a barrier: all earlier draws touching the rectangle must be finished first. A copy to a texture can overwrite texels a later draw samples. The renderer invalidates its decoded-texture cache over the written range at that point.

**8 PRELOAD**: a TMEM preload (RAM read into TMEM). Words: 0 RAM address, 1 TMEM even address, 2 TMEM odd address, 3 count, 4 type (3: RGBA8 split), 5 bytes read.

**9 TLUT**: a palette load. Words: 0 RAM address, 1 TMEM address, 2 bytes.

**10 INVAL**: texture cache invalidate. Word 0 is the raw BP_TEX_INVAL value.

**11 SYNC**: draw done or token (`gx_backend.sync`). Everything before it must be visible to the CPU. A PE record with the kind follows it.

**12 EFB**: a CPU EFB access. Word 0 is x bits 0-15 and y bits 16-31. Word 1 is bit 0 z, bit 1 write (poke). Word 2 is the value (peek: the result; poke: the value written).

**13 RESET**: gc reset (the EFB and TMEM are cleared).

**14 END**: totals, written when the emulator exits normally. Words 0-14 are the record count per type (index = type), words 15-16 are the total taps (low word, high word), and word 17 is the count of PE records (type 15). `gxt_stat --check` compares these totals with what it read.

**15 PE**: a pixel engine event, from the `pe_obs` hook in `src/gc/pe/pe.cpp` (set while tracing). Word 0 is the event, word 1 its value:

| Word 0 | Event | Word 1 |
|---|---|---|
| 0 `GXT_PE_FINISH` | draw done raised (right after its SYNC) | PE_ISR enables (bit 0 token, bit 1 finish) << 16 |
| 1 `GXT_PE_TOKEN` | token set, no interrupt (BP 0x47) | token, enables << 16 |
| 2 `GXT_PE_TOKEN_INT` | token set with interrupt (BP 0x48) | token, enables << 16 |
| 3 `GXT_PE_RD` | CPU read of PE_ISR or PE_TOKEN | the register offset (0x0A, 0x0E) |
| 4 `GXT_PE_WR_ISR` | CPU write of PE_ISR (acknowledge, enables) | the value |

A sync counts as observed by the CPU when a CPU event (3 or 4) comes after it and before the next SYNC. The CPU events are written from the CPU thread; a PE access first waits for the GX side (`gx_poll`), so with `--gx-inline` (the study's setting) they are in command-stream order.

## Classifying draws for the batch model

`gxt_state_overwrite` is true when z test and z write are on, z comes before texturing, colour update is on, and there is no alpha kill, z texture, blend or logic op. The old `SUB` flag doesn't count, because the bit does nothing. In such a batch only the last visible pixel per position matters, so an ISP can resolve visibility for the whole batch before the TSP shades. Every other draw must run per primitive in order and flushes the batch before it. The QUAD masks give both views: `shaded` is what the sw renderer shaded in submission order (with early z, overdrawn pixels are still shaded when they pass the z test at the time), while `written` together with z order lets a model compute the per-batch visible set.

## Files

- `src/gc/gx/sw/sw_trace_fmt.h`: the format constants (no includes).
- `src/gc/gx/sw/sw_trace.h`, `sw_trace.cpp`: the writer and its hooks.
- `src/gc/gx/sw/sw.cpp`, `sw_raster.cpp`, `sw_pe.cpp`: the hook points, each one `if (sw_trc)`.
- `src/gc/pe/pe.cpp`: `pe_obs`, the PE event hook (a null pointer test when not tracing).
- `src/gc/gx/tex/tex.cpp`: `tex_taps_get` (tap addresses) and `tex_map_get`, sharing the level selection with `tex_sample`.
- `src/gc/gx/tev/tev.cpp`: `tev_fetch_plan` and `tev_atest_kills`.
- `fpga/trace/`: the reader library, `gxt_stat`, and the `gx_trace` ctest (labels `full;fpga`). The test traces `cube_tex` frames 20 and 21 (XFB copies), checks the run's frame CRCs and runs `gxt_stat --check`. `gx_trace_ind` (label `fpga`) checks a trace of the `gx_ind` hardware test, whose indirect fetches include unshaded pixels.
- `tests/gx_trace_test.cpp`: unit tests for tap addresses against sampled values (I4, I8, IA8 and RGBA8; RAM and TMEM; wrap modes; odd sizes; nearest, bilinear and trilinear mips) and for the fetch plan's dependent marks.
