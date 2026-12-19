# GX command processor, FIFO and vertex loader

What the CPU sees of the CP FIFO (registers, status bits, interrupt line, the PI FIFO), what the CP does with the bytes, and the vertex loader rules. `src/gc/cp`, `src/gc/pi`, `src/gc/gx/gx_fifo.cpp`, `gx_cp.cpp` and `vtx/` implement it. The FPGA C model starts after the transform unit, so none of this is in `fpga/model`.

**Measured on one Wii. No GameCube has confirmed any of it.** The Wii registers hold 29 bit addresses; a GameCube may hold fewer bits. nullGC gives the FIFO registers the Wii widths only with `--wii-fifo`. By default it keeps the 2006 GameCube layout **(choice)**: 26 bit addresses, the PI wrap flag at bit 26 (0x04000000) and written with the wptr, the CP high halves & 0x3FF. Every other rule here applies in both modes. Lines marked **(choice)** were not measured.

## CP registers (0xCC000000)

- Every FIFO register 0x20-0x3E (base, end, hi, lo, dist, wptr, rptr, bp) stores its low half & 0xFFE0 and its high half & 0x1FFF: 29 bit, 32 byte aligned (GameCube layout: & 0x3FF, 26 bit, **(choice)**).
- CR (0x02) reads & 0x3F, perf select (0x06) & 7. The token (0x0E) and 0x04, 0x08, 0x0A, 0x0C read 0.
- dist is a plain register. A wptr or rptr write does not touch it. It changes only by a dist write, +32 for each linked gather pipe burst, and -32 for each 32 byte line the CP fetches, all mod 2^29 (2^26 in the GameCube layout). A dist written out of step with the pointers stays out of step: dist 0 with wptr 0xA0 ahead reads 0x1FFFFF60 after the drain.
- The CP wptr wraps to base after the burst written at end (end inclusive). Only that burst wraps; a wptr past end runs on.
- The CP reads while rptr != wptr. dist plays no part: dist = size with wptr on rptr reads nothing, dist 0 with wptr ahead reads everything.
- rptr moves in 32 byte lines. A command that is not all there is fetched up to wptr anyway, and the CP waits inside it.

## Status (CP 0x00) and the CP interrupt

- bit 0 OVF is set while dist > hi, bit 1 UNF while dist < lo. Both compare the unsigned 29 bit values, strictly, so a wrapped dist reads as over hi. Both are sticky. CP 0x04 bits 0/1 clear them, and a bit whose condition still holds is set again at once. They are evaluated with reads off too, and whatever the CR enables are. This is always on now: `--gx-watermarks` is gone, so retail overflow handlers run (a behaviour change for games whose hi watermark is reached).
- The threaded GX consumer gives the CPU what inline mode gives it: a burst that would take dist over hi first waits for the consumer, and the consumer's own fetches set OVF only when dist wraps below 0. So OVF reflects bytes the CP could not read, not how far behind the host's GX thread is.
- bit 2 is rptr == wptr, not dist == 0. It is set at dist == size with wptr on rptr, and clear at dist 0 with wptr ahead.
- bit 3 is clear while the CP is inside a command: a draw waiting for vertices, or a command not all there. It is set with reads off.
- PI INTSR 0x800 = (OVF and CR bit 2) or (UNF and CR bit 3), or the breakpoint line. It is a level: dropping an enable drops the line.

## Overflow

Nothing blocks and nothing saturates. Every burst is written at the PI wptr, so unread slots are overwritten, and dist keeps adding up. Reads on afterwards: the CP reads from rptr slot by slot until rptr == wptr and runs what the slots hold now. After 40 bursts into a 32 slot ring it runs slots 0-7 (bursts 32-39) and dist ends at 0x400. A full lap brings wptr back onto rptr and nothing is read.

nullGC's gather pipe still waits while the ring is full and the CP can make progress **(choice)**: the hardware GP drains while the CPU works, nullGC's takes no time. With reads off, or a breakpoint, a full ring is overwritten as on the hardware.

## PI FIFO (0xCC00300C-0x14)

- base, end and wptr store & 0x1FFFFFE0.
- The PI wptr wraps to base after the burst at end (end inclusive) and sets bit 29 (0x20000000). The bit is sticky across later wraps; a wptr write clears it (it can't be written).
- GameCube layout (default, **(choice)**, not measured): & 0x03FFFFE0, the wrap flag at bit 26 (0x04000000), and a wptr write stores the flag as written, as nullGC did before. This is the 2006 code's layout, kept so GameCube software sees the flag where it did before.
- The CP wptr wraps on its own against the CP end, so the two rings can disagree.

## PI FIFO reset (0xCC003018 = 1)

CR becomes 0x10, hi 0x1FFFFFE0 (all ones), lo 0, perf select 0. OVF/UNF and the CP line clear. PE 0x0A (interrupt enables) becomes 2, the PE token 0, and the PE token and finish lines clear. PE 0x0C (meaning unknown) goes from 6 to 4. It reads 6 again at the probe kernel's next read after its own reset, which follows a CP init, a PE 0x0A write and a stream; the captures can't tell which one does it, nullGC puts it back at a PE 0x0A write **(choice)**. Kept: CP base, end, wptr, rptr, dist, bp, the PI FIFO registers with the wrap bit, the PE config registers 0x00-0x08, and the EFB colour (r4). Round 3 (seed 7) also saw the EFB z kept; round 4 did not check z. A primitive announced but not all sent is dropped. Afterwards SR = (wptr == rptr) << 2 | 8.

Before the probe kernel wrote anything, the Wii read PE 0x00 = 0x10, 0x02 = 0xF038 and 0x0C = 6 (r3 item 132, r4 P0 `prep`). Whether those are power-on values or what the loader left is not known; nullGC starts with them **(choice)**.

## Vertex loader

- The array stride register is 8 bits: 256 acts as 0, 257 as 1, 0x1234 as 0x34. This holds for indexed attributes and LOAD_INDX_A-D. The array base needs no alignment.
- Normals: s8 scales by 2^-6 and s16 by 2^-14. u8 and u16 are not scaled: u8 255 is 255.0, u16 1 is 1.0. Direct NBT uses the same scales.
- A position index of all ones skips the vertex: index8 0xFF and index16 0xFFFF. It was seen on points (not drawn). nullGC leaves the vertex out of the draw for every primitive **(choice for lines and triangles)**: a strip or fan closes up over it, which shifts the winding parity (and so the culling) of every later strip triangle. Restarting the strip at the skipped vertex would be an equally good guess. A colour index of 0xFFFF reads its element normally.
- Quads (0x80) and primitive 1 (0x88) take vertices 4 at a time as (v0 v1 v2)(v0 v2 v3). A trailing group of 3 still draws (v0 v1 v2); a trailing 1 or 2 draws nothing.
- A VAT A write (LOAD_CP 0x70-0x77) followed directly by a draw, with no byte between them, lands after that draw: the draw decodes all its vertices with the old VAT A, and its vertex size too. Any byte between (a NOP, a BP/CP/XF write, another draw) lets it land first. The SDK writes VAT B and C after A, so it never hits this. A format change hit this way desyncs the stream, which is the "no draw done" hang of round 3. Array base writes take effect at once.

## How it was measured

The probe kernel (`hw-tests/wii/gxk.c` and its round 3/4 copies) runs a script of register reads and writes and gather pipe bursts, then a frame. Rules were frozen (sha recorded) before each held-out capture on a new seed, and a verifier then captured more frames on another seed. The captures stay out of the tree; the unit tests carry small vectors taken from them (`tests/gx_fifo_test.cpp` t_regs, t_watermarks, t_pi_fifo, t_overflow, t_pi_reset, t_vat_lag, t_prims; `tests/gx_vtx_test.cpp` t_nrm). `t_gc_fifo` covers the default GameCube layout and `t_wm_lag` a GX thread behind the CPU with a 64 byte hi watermark.

Three no-oracle hw-tests had relied on what the Wii contradicts and were fixed: `gx_fifo.S` and `gx_xf.inc` write a NOP between a VAT A write and the draw, `gx_fifo.S` and `gx_pe_irq.S` set the PE enables after the PI FIFO reset.

nullGC (`--gx-inline`) re-run on the same scripts and compared word for word with the hardware, before / after this change:

| Capture | Words or cells | Before | After |
|---|---|---|---|
| r3 regh (registers, watermarks, rings, seed 77) | 1806 words | 463 | 0 |
| r3 vf_reg (verifier, seed 191, with dist corners) | 1569 words | 386 | 0 |
| r4 hO / hR1 (overflow, drain, seeds 73 and 97) | 950 fields | 256 | 0 |
| r4 vO / vR1 (verifier, seed 311) | 558 fields | 167 | 0 |
| r4 O0-O6, R1, R1b-d (fit) | 2439 fields | 486 | 0 |
| r4 hP0 / vP0, hP3 / vP3 (reset, seeds 73, 97, 311) | 609 fields | 116 | 3 |
| r3 htc / vf_tc (normals) | 3240 reads | 424 | 0 |
| r3 h20 / vf_h20 (quads, 0x88) | image | 2428 px | 0 |
| r3 vf_skip / vf_skip2 (all ones index) | image | 5 px | 0 |
| r3 hidx / vf_idx (stride, index widths) | image | 1337 px | 1003 px |
| r4 race VAT bands (xhold 60613, vcorner 71129, hold 52017, ladder) | 469 cells | 60 | 2 |

These rows were rescored with `--gx-inline --wii-fifo`. What is left in them is outside these rules. Every hidx/vf_idx pixel left is on a colour 1 only case (a stale channel 1, not pinned). The reset frames went from 39 to 3 with PE 0x0C = 4 after the reset, back to 6 at a PE 0x0A write, and the starting PE 0x00/0x02/0x0C values above. The 3 left are one z peek per P0 frame, at the centre of the rect drawn before the pulse: the Wii reads all ones there (and 0x800000 elsewhere in the same rect), nullGC 0; the round 4 verifier left the EFB z unverified for this reason. The other z peeks match with the z peek format of GX_PIXEL.md. The fit frames P1* now match on every register field. The aborted-fill frames hP2_s73 and hP2_s97 (and the fit P2a/P2b) still differ in 337,920 image pixels each: the pixels of a fill cut by the reset are not pinned (see Open); their register fields match. The 2 VAT cells left are the two stray pixels the verifier could not explain; with the XF matrix pair loads and the stale attributes of GX_RASTER.md in, the XF band and the VAT B/C and VCD cells of these captures match. Timing captures (r4 R2, P2) are not in the table.

## Open

- R2, a realistic overflow with reads on: only the structure is pinned (final dist a multiple of the size, rptr == wptr, tokens never go back, the last burst runs last). The number of lost laps depends on the CP's fetch rate, which is not modelled; nullGC's gather pipe waits instead.
- The live rptr while the GP runs is always a multiple of 32 and runs ahead of the PE by about 4 KB plus 35 queued rects. nullGC's GP takes no time, so it is not modelled.
- Breakpoints: where the CP stops, commands across it, clearing. nullGC stops after the command over it and fetches that command's line.
- PI FIFO reset: which GP state it clears (genmode, XF 0x1009, BP 0x41 and 0x59 changed in one training bisection, not held out), what PE 0x0C means and whether a write changes it, whether the EFB z is kept in general (kept in r3 on seed 7, not checked in r4), a primitive cut inside a burst, the pixels of an aborted fill.
- PE 0x00/0x02/0x0C at power on: nullGC starts with the values the Wii read before the probe kernel (16, 0xF038, 6), which may be what the loader left.
- The whole FIFO register layout on a GameCube: widths, the wrap flag position and whether it can be written (round 3 item 193, blocked: no GameCube was available).
- The vertex array cache: array reads go through a cache that is not coherent with RAM and survives frames; INVAL_VTX and a GP reset empty it; rewriting a base does not. Its size, lines and replacement are not known, so nullGC still reads RAM at every vertex.
- An attribute missing from the VCD: done in the XF (GX_RASTER.md, Transform: the colour 0 ring, the last normal / texcoord). Whether a vertex skipped by an all ones position index takes part is not measured; nullGC drops it before the XF.
- LOAD_XF with a length above 15: the CP takes all L+1 words and the XF writes only (L & 15) + 1 (one seed, not frozen).
- All ones indices in lines, strips and fans; VAT B/C and the VCD directly before a draw; unknown opcodes and a desynced stream (the round 3 hang frames F, J and L still finish on nullGC); undefined component formats.
