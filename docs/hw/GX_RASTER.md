# The GX rasterizer, as measured

From clip space to pixels: the transform unit's arithmetic, clipping, the triangle setup, the per pixel values, the texture filter, the TEV, fog, blending and the EFB copies. `src/gc/gx/xf`, `setup`, `tex`, `tev` and `sw` implement what is described here, and every renderer uses them or the same integers.

**Measured on one Wii. No GameCube has confirmed any of it.** The rules come from captures of our own test scenes only.

## How sure is each part

"Held out" means that the rule was frozen before the scene was captured. The last column is what nullGC's own code gives on the saved captures (color and z compared, 8 unreliable EFB cells of that console left out).

| Part | Status | nullGC against the captures |
|---|---|---|
| coverage, z, color of unclipped triangles | exact, held out | 0 of 1,211,905 px in 88,504 triangles, see the limit below |
| the same, the scenes the rules were made with and checked on first | exact | 0 of 1,361,969 px in 113,520 triangles |
| clipping, reject, window transform, strips, fans, quads | exact, held out | 0 of 399,283 px in 37,042 primitives |
| the same, the scenes the clipping rules were made with | exact | 0 of 1,178,702 px |
| coverage only scenes (clip, cull, scissor offset, lines, points, near w = 0) | exact | 0 of 2,855,768 px |
| lines and points | 493 of 495 lines, 165 of 165 points, held out | 4 px, one line (below). The other failing line is an unreliable EFB cell |
| texture coordinates, w equal at the three vertices | exact, held out | 0 of 129,394 px |
| texture coordinates of 65536 texels and more, w equal | exact, not held out: the rule was made from this one scene | 0 of 135,168 px, 24 quads up to 11.5 million texels |
| texture coordinates with a divide | **approximate** | 89 of 122,123 px held out (0.07%, point sampled or filtered); 2.0% (2,333 of 114,075 px) with magnified bilinear over thousands of texels |
| filter, lod, wrap | exact given the coordinates | all of the texture scenes above |
| scissor edge at su pixel 1364 or more | **wrong**, 14 triangles | 425 px, the cause is unknown |
| sample positions other than the center (BP 1-4) | **not modeled** | see below |
| everything under "Unknown" | our choice | - |

## What the counts cover

The main set is a selection of the saved captures: the final ones of each measurement, 177 frames, 427,723 primitives. 3,836 of its 9,263,307 drawn pixels differ, where the code before these rules had 7,955,554. 3,407 of the 3,836 are texture pixels (640 of them read mip levels past the 1x1 one), 425 are the scissor limit and 4 are the line.

The main set leaves out the earlier and the special captures. Of those, these differ:

| Capture (fintex, fincover, cover) | Differ | What it is |
|---|---|---|
| e6 | 1 of 895,285 px | filter, wrap modes and huge coordinates; the pixel is bilinear, w equal |
| e5 | 12 of 408,823 px | random gradients, w equal |
| e2 | 9 of 479,760 px | 1D gradients, w equal |
| e3 | 3 of 699,053 px | the same |
| x3 | 324 of 245,704 px | one nibble of the sample positions changed at a time |
| x4 | 31,105 of 309,444 px | all sample positions set to other values |
| a2 | 12,965 of 573,849 px | sample position registers 0 and 0xBBBBBB |

- The 25 pixels of the first four, and 1 more in the main set, have equal w. So equal w is exact on the held-out scenes only: a few last-bit errors are left in older ones, and their cause is unknown.
- The other saved captures have no differing pixel beyond the same line once more (h4l). finplane s4 was not compared: its script makes other triangles now than when it was captured.

## Transform

The transform unit works on 24 bit mantissas and truncates.

- `mul` cuts the product toward 0.
- `add` first cuts both operands to 2 bits below the larger one's last bit, adds, and cuts the sum toward 0.
- `rcp` is a table of 64 segments with one Newton step. It is never above the true value, so 1/1.0 is 1 - 2^-24.

A matrix row is `add(add(x m0, y m1), add(z m2, m3))`. The window position is `add(mul(mul(X, rcp(W)), scale), offset)`. A whole window coordinate right of the offset therefore comes out 1/12 pixel low.

Positions snap to **1/12 pixel**: `su = floor(12 window)`, clamped to 0..16383, before the scissor offset is subtracted. z is floored and clamped to 24 bits.

## Clipping

1. A triangle with all three vertices beyond one side of the view volume is dropped (`z >= 0` for far, strict compares for the others). The test is repeated after the near plane and at the end.
2. Passes run in the order far (`Z < 0` is inside), near (`Z >= -W`), `X >= -2W`, `X <= 2W`, `Y >= -2W`, `Y <= 2W`. Before a pass the clipper stops if no vertex is outside any plane.
3. A pass that cuts starts its output at the crossing that comes back in. A pass that doesn't cut moves the last vertex to the front. The polygon is drawn as a fan from its first vertex. This order matters, because the first vertex anchors the planes.
4. A new vertex between an outside vertex a and an inside vertex b is at `t = da rcp(da - db)`, `p = a (1 - t) + b t`. Its z goes through the window transform like any other.
5. Colors of new vertices are perspective correct: `((ca wa) (1 - t) + (cb wb) t) rcp(w)`. They are cut to 8 bits after every plane.

Culling uses the sign of the snapped area. Zero area triangles are dropped.

## Lines and points

- Lines skip the view volume test. They are clipped, both ends are snapped, then the line is widened by the width (1/6 pixel units, so +-width in 1/12) across the minor axis: in y if |dx| > |dy|, else in x.
- With the aspect bit: in y if |dx| > 2|dy|, by half the width. Otherwise in x by the full width.
- The quad is split 012 023, starting at the first end on the minus side, or on the plus side when the line runs toward lower coordinates. Attributes are constant across.
- Points are squares of +-size. The aspect bit does nothing. A clipped point is dropped.

## Setup

The sample is the pixel center, 12 p + 6, with a top left rule. Attributes are planes through the triangle's **first** vertex. z and colors are linear in screen space; colors are not perspective correct. The integer formulas, with the rounding of every step and the bit widths, are in `src/gc/gx/setup/setup.h`.

Two properties are easy to miss:

- z and colors are evaluated at the center of a 2x2 quad. The pixel offsets are added with fewer bits. A shallow gradient can give both columns of a quad the same value.
- Texture coordinates have 18 integer bits: past +-131072 texels they wrap (131072 is -131072, 262144 is 0). If the largest of a triangle's three, after the wrap, is 65536 texels or more, every pixel gets **half** the coordinate. The limit is in texels, not in repeats: 1001 repeats of an 8 texel texture are not halved.
- A texture coordinate that would be a whole number of 1/128 texels comes out one step lower. A bilinear 1:1 copy therefore mixes in 1/64 of the neighboring texel.

With w and q equal at the vertices there is no divide. Otherwise s/w, t/w and 1/w are planes, and each pixel takes one reciprocal and two products. The last bits of the hardware's divide are not solved.

## Texture filter

Given the s17.7 texel coordinates of a 2x2 quad:

- lod: the largest |ds| or |dt|, not a length. Edge mode uses p1-p0 and p2-p0, diagonal mode p3-p0 and p2-p1 with no factor. For a negative difference |d| is ~d.
- log2 is piecewise linear, in 1/32. The bias is added, then a negative lod selects the magnification filter. The min and max lod apply after that choice.
- Bilinear: 6 bit weights, first in s, then in t, each result truncated to 8 bits.
- Mip nearest rounds the lod. Mip linear blends with a 5 bit weight and truncates.
- With mirrored wrap, bilinear and mip linear, the position in the smaller level is halved after the mirroring.

Only RGBA8 textures in RAM were measured.

## TEV

a, b and c are the low 8 bits of their source, d is the whole signed 11 bit value.

- `l = a (256 - c9) + b c9`, `c9 = c + (c >> 7)`.
- Scale 1, 2, 4 (n = 0, 1, 2): `((d + bias) << n) + (((+-l << n) + 128) >> 8)`. The rounding comes after the sign.
- Scale 1/2: `(d + bias +- (l >> 8)) >> 1`. Nothing is rounded.
- The last stage leaves the unit as its **low 8 bits**. An unclamped result wraps, also for the alpha test.
- The constants 7/8, 6/8 and 5/8 are 223, 191 and 159. The others are 32 k (8/8 is 255).
- Compares add c or 0 to d.

Indirect texturing:

- The offset is the **high** bits of the texel for the 5, 4 and 3 bit formats (`v >> 3, 4, 5`). The bump alpha is the rest, shifted to the top of 8 bits. The 8 bit format uses `v & 0xF8`.
- A matrix gives `(m0 s + m1 t + m2 u) 2^(e - 20)` in 1/128 texels, floored. Only 5 bits of e work.
- The dynamic matrices first cut the coordinate to 11 bits, s8.2 texels.
- The wrap is applied to the coordinate, then the offset and the previous stage's result are added.

## Fog

The fog has one factor for a whole 2x2 quad. Numbers are 12 bit mantissas and products are cut to 12 bits. `src/gc/gx/setup/fog.h` has every step.

- z: if the triangle covers all 4 pixels, the plane at the quad's center. Otherwise the plane at one of the covered pixels, by a fixed table. Both add 1/2 and floor. Covered means after the scissor and after early z. Pixels killed by the alpha test or late z count.
- With a z texture: the smallest texel of the covered pixels. In add mode the floor of the center's z is added to it.
- Perspective: `den = (b - (z >> shift)) & 0xFFFFFF`. It **wraps** when z is past b. Then a times `round(2^23 / den)`, from den's top 12 bits. An exact divide does not match.
- Orthographic: `a z`, with z's top 12 bits. The shift is not used.
- Range adjust: K is interpolated between the registers, which are 32 pixels apart. It is 1 at the center. K = 0 acts as 1/16.
- Types 1, 2 and 3 are all linear. The exponential ones use a 256 entry table.
- The 8 bit factor F blends as `F9 = F + (F >> 7)`, `(c (256 - F9) + fog F9 + 128) >> 8`, on r, g and b.

## Blend and dither

- `min(255, (s fs + d fd) >> 8)`, one sum, **not rounded**. A factor f is used as `f + (f >> 7)`.
- The subtract bit (BP 0x41 bit 11) **does nothing**, with any factors, blending on or off. This is a surprise, because public register lists call it subtract. Two independent checks on the console agree, and nullGC follows them. A game that uses the bit has not been tried.
- Dither for RGBA6: `(v + m - (v >> 6)) >> 2`, m = 0 2 / 3 1.

## EFB copies

In this order:

1. Vertical filter on r, g, b: `((p (c0 + c1) + t (c2 + c3 + c4) + n (c5 + c6)) >> 6) & 511`, then at most 255. Without the clamp bits the lines above and below are the EFB's, outside the rectangle.
2. Gamma, for texture copies too. Selection 3 is 2.2, the same as 2.
3. y, u, v.
4. Texture: the 2x2 box averages the stored bytes, cut. XFB: u and v are `(left + 2 even + odd) >> 2`, and the first pair uses its even pixel as left.
5. XFB y scale: output line i is at `t = i s` and lerps the bytes of source lines `t >> 8` and the next one. There are `(h - 1) 256 / s + 1` lines.

Bits 4-6 of BP 0x52 are the texture format. In the first four (I4, I8, IA4, IA8) bit 3 stores red instead of y. Bits 15 and 16 do nothing.

| Pixel unit | nullGC against the captures |
|---|---|
| TEV, held out | 0 of 1,351,648 px |
| blend, logic ops, dither, held out | 0 of 2,027,472 px |
| TEV lerp and alpha blend, every combination of inputs | 0 of 12,164,832 px |
| TEV and blend, the scenes the rules were made with | 0 of 7,434,064 px, without two scenes that read undefined color channels |
| fog, held out (h2) | 0 of 3,717,032 px |
| fog, the other scenes | 0 of 14,294,704 px, without f15 and scenes with readbacks in another format |
| fog f15, register corner cases | 1,280 of 208,640 px: one triangle, a sum past the exponent range |
| a second, independent set of scenes (TEV, blend, fog) | 0 of 7,434,064 px |
| copies, held out | 0 of 968,484 bytes, 25 of 280 copies read a line outside the EFB and are left out |
| copies, the independent set's 720 | 0 of 2,478,893 values |
| indirect, held out | 72 of 2,703,296 px, all at texel boundaries of the texture coordinate |

The software renderer, its generic path, 4 threads and the WebGPU backend give the same 86,425,120 values on these scenes.

## Unknown

Not measured, so nullGC's behavior is a choice:

- texture coordinates of clipped triangles and the offsets of line and point coordinates. They are interpolated like positions, and the offset goes to the plus side.
- projected texture coordinates (q other than 1). They use the same planes, with s/w and q/w.
- texture coordinates with a divide from 65536 texels up. nullGC wraps and halves them by s/w (scaled as in setup.h), which is a guess.
- lit colors and the lighting arithmetic, which stays IEEE single. Lit colors are converted to 8 bits the way vertex colors are.
- the second color channel, 16 bit z and antialiasing.
- copies and blending of RGB565, copies of z, copies with an odd rectangle, y scale above 256, and the field mode bits. nullGC uses the RGB8 copy steps for RGB565 and keeps its older format table for z.
- fog with the field mask, with a z texture's bias, with a = 0 and a denominator of 0 (seen once), or with a sum past the exponent range (one case gave 0, nullGC gives the maximum).
- indirect exponents above 19.
- mip levels past the 1x1 one. nullGC stays at the last level.
- w = 0, infinities, NaN and denormals.
- what the hardware does past its own internal widths.

Known and not modeled:

- A bump alpha source in TEV stage 0 misplaces quads on the console. nullGC draws them in place.
- Other sample positions are **partly measured**: BP 1-4 move the sample, and captures x3, x4 and a2 show where axis-aligned edges fall then. Sloped edges and some ties are unexplained, attributes were not measured. nullGC always samples the center.
- The scissor limit in the table. A guess is a 14 bit limit, 12 x 1365 = 16380. The usual 342 offset never gets there.
- One line, (7911, 8214) to (7805, 8292) in 1/12 pixel, width 8, aspect bit on. The Wii drops one of its two triangles.

## How it was measured

The resident monitor (`hw-tests/wii`) drew scenes of random primitives, each in its own scissor tile, and read the EFB back. Scenes contain 0.3 to 900 pixel triangles, edges that go through sample points, slivers, perspective, random viewports, matrices and scissor offsets. z was read with 23 bits.

`tests/gx_wii_test.cpp` replays a selection through the whole pipeline: 45 scenes, 80,318 drawn pixels from `tests/data/gx_wii.bin`. 43 of them (2,132 primitives, 70,718 pixels) were picked at random before any comparison. The other two are rows of huge texture coordinates, added with the rule for them. 4 pixels differ, all with a texture divide. The code before these rules got 57,285 of 72,301 wrong in the 43. In `NGC_GX_WEBGPU` builds the same scenes also run on the WebGPU backend, which must give every pixel the software renderer gives. The file stores a hash for each pixel, not the pixel. The full captures (about 28 million pixels) are not in the repository.
