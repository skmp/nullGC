# The GX rasterizer, as measured

From the vertex to the copied image: the transform unit's arithmetic, lighting, texture coordinate generation, clipping, the triangle setup, the per pixel values, the texture filter, the TEV, fog, blending and the EFB copies. `src/gc/gx/xf`, `setup`, `tex`, `tev` and `sw` implement what is described here, and every renderer uses them or the same integers. The exact steps and tables are in [GX_PIXEL.md](GX_PIXEL.md).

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
| texture coordinates, with and without a divide, q of any sign, 65536 texels and more | exact, held out | 0 of 14,815,400 px |
| normals, lighting, texgens, post transform, emboss | exact, held out | 3 of 1,192,640 points, all three the same EFB cell, which read back white |
| color texgens | **approximate** | 933 of 24,000 points |
| filter, lod, wrap | exact given the coordinates | all of the texture scenes above |
| scissor edge at su pixel 1364 or more | **wrong**, 14 triangles | 425 px, the cause is unknown |
| sample positions other than the center (BP 1-4) | **not modeled** | see below |
| everything under "Unknown" | our choice | - |

## What the counts cover

The texture coordinate and lighting rows are this code run on the saved captures of those measurements, the ones the rules were made with included. The final rules were frozen before 600,723 of these px (divide) and 72,000 of these points (lighting, texgens, emboss) were captured. One scene of 100,258 px was left out: its script makes other triangles now than when it was captured. Two scenes of 4,000 points that write state between points without enough padding differ in 1,997 and 1,996 points, because the transform unit reads its memory late (see "Unknown").

The other rows and the rest of this section were counted before the divide was solved. There the main set is a selection of the saved captures: the final ones of each measurement, 177 frames, 427,723 primitives. 3,836 of its 9,263,307 drawn pixels differed, where the code before the first rules had 7,955,554. 3,407 of the 3,836 were texture pixels (640 of them read mip levels past the 1x1 one), 425 are the scissor limit and 4 are the line.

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

- The 25 pixels of the first four, and 1 more in the main set, have equal w. They were not counted again with the solved divide.
- The other saved captures have no differing pixel beyond the same line once more (h4l). finplane s4 was not compared: its script makes other triangles now than when it was captured.

## Transform

The transform unit works on 24 bit mantissas and truncates.

- `mul` cuts the product toward 0.
- `add` first cuts both operands to 2 bits below the larger one's last bit, adds, and cuts the sum toward 0.
- `rcp` is a table of 64 segments with one Newton step. It is never above the true value, so 1/1.0 is 1 - 2^-24.

A second unit works on **12 bit** mantissas: normals, light directions, all of lighting and the dot product of emboss. Its inputs (matrix and light words too) are cut to 12 bits first, `mul` and `add` follow the same rules with 12 bits, and 1/x and 1/sqrt(x) are plain tables with no Newton step. A dot product is `add(add(x x', y y'), z z')`. So 1/sqrt(1.0) is 4095/4096. `src/gc/gx/xf/xf_lu.h` has the tables.

A matrix row is `add(add(x m0, y m1), add(z m2, m3))`. The window position is `add(mul(mul(X, rcp(W)), scale), offset)`. A whole window coordinate right of the offset therefore comes out 1/12 pixel low.

Positions snap to **1/12 pixel**: `su = floor(12 window)`, clamped to 0..16383, before the scissor offset is subtracted. z is floored and clamped to 24 bits.

## Lighting

All in 12 bits. N is the normal after the normal matrix. It is **not** normalized, its length goes into the factor. L is the light position minus the eye space position.

- Diffuse (function not 0): `(N.L rs(N.N)) rs(L.L)` with the spot bit (bit 10 of the channel control), where rs is 1/sqrt. Without that bit the last factor is `rs(|N.L|)`. Functions 1 and 3 keep the sign, 2 clamps at 0.
- Attenuation (bit 9): p = L.dir (spot) or N.dir (specular), 0 when it is negative. Specular is also 0 when N.L < 0, but not when N.L is exactly 0. c = p rs(L.L) or p rs(N.N).
  - numerator `(a0 + a1 c) + (a2 (p p)) rcp(L.L or N.N)`, 0 when negative
  - denominator, spot: `(k0 + k2 L.L) + k1 (L.L rs(L.L))`; specular: `(k0 + k1 c) + (k2 (p p)) rcp(N.N)`
  - a denominator of 0 acts as a huge reciprocal, and 0 times it is 0
- A light color byte counts as 256 c / 255. Each light adds trunc(factor color), held to +-255, to an integer sum that starts as the 8 bit ambient color. After every light, 0 to 7, the sum is held to -256..255. A negative sum is 0 at the end.
- The result is `((sum + (sum >> 7)) material) >> 8`. With lighting off it is the material.

## Texture coordinate generation

24 bits, rows as for positions.

- The normalize option multiplies by `rs((s s + q q) + t t)`, with the 12 bit table. A zero vector stays zero.
- Emboss: `s' = add(s, (L.B) rs(L.L))`, t with the tangent. s and t are those of the source texgen before its post transform, **not divided** by the source's q, and the result has q = 1. Emboss has no post transform.
- Color texgens: the 8 bit lit color / 255. The low bits are not solved.
- The transform unit divides by q: what leaves it is `s rcp(q)`, `t rcp(q)` and `rcp(w) q`. When q is 1 this still multiplies s and t by 1 - 2^-24, except for emboss, for color texgens, and for a 2 row texgen without post transform when the vertex has only a position and one texture coordinate and there is one texgen.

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
- A texture coordinate that would be a whole number of 1/128 texels comes out one step lower. A bilinear 1:1 copy therefore mixes in 1/64 of the neighboring texel.

## Texture coordinates

There is a divide in every pixel. The code skips it only when all three 1/w q are the same and a power of 2 (less the last bits), where the result is the same. Negative numbers are ones' complements all the way through.

1. W = `rcp(w) q` of the three vertices is scaled by one power of 2, so that the largest is in [0.5, 1).
2. s goes to 20 fraction bits (36 bits, wraps) and is multiplied by the texture size (38 bits, wraps). So coordinates wrap at +-131072 texels.
3. A block exponent K, 14 down to 7, comes from the largest of the three products. They are cut to K + 2 fraction bits, 15 at most, and multiplied by W. The three products of s, of t and the three W are the planes.
4. Each pixel takes |q| from its leading one, cut to 21 bits, through a 32 entry table and one Newton step. The reciprocal is floor(2^41 / m) or one less.
5. The product with the plane value of s drops 19 bits, is shifted by K and q's exponent, and its low **25 bits** are the s17.7 coordinate. It wraps and does not saturate.
6. With K = 7, 65536 texels and more, the pixels shift by 8, so they get **half** the coordinate. The limit is in texels, not in repeats: 1001 repeats of an 8 texel texture are not halved.

`src/gc/gx/setup/setup.h` has the exact form.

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
- An indirect stage samples for all 4 pixels of a quad, also for those the triangle doesn't cover. Their coordinates count for the lod of the next sample.

Z texture: an 8 bit z is the texel's **alpha** (seen with RGBA8 textures), 16 bits are alpha and red, 24 bits are r, g, b.

## Fog

The fog has one factor for a whole 2x2 quad. Numbers are 12 bit mantissas and products are cut to 12 bits. `src/gc/gx/setup/fog.h` has every step.

- z: if the triangle covers all 4 pixels, the plane at the quad's center. Otherwise the plane at one of the covered pixels, by a fixed table. Both add 1/2 and floor. Covered means after the scissor and after early z. Pixels killed by the alpha test or late z count.
- With a z texture: the smallest value of the covered pixels. The value is the texel, in add mode plus the floor of the center's z. It wraps to 24 bits **before** the smallest is picked.
- Perspective: `den = (b - (z >> shift)) & 0xFFFFFF`. It **wraps** when z is past b. Then a times `round(2^23 / den)`, from den's top 12 bits. An exact divide does not match.
- Orthographic: `a z`, with z's top 12 bits. The shift is not used.
- Range adjust: K is interpolated between the registers, which are 32 pixels apart. It is 1 at the center. K = 0 acts as 1/4096, which is 1/16 of the last unit of the 4.8 number.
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

A clear (bit 11) covers the source rectangle with its width rounded **up to a multiple of 4**, from the rectangle's left edge. The height is not rounded.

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
| indirect, held out | 0 of 2,703,296 px |

The software renderer, its generic path, 4 threads and the WebGPU backend give the same 86,425,120 values on these scenes.

## Random scenes

A last check drew random scenes of every unit, one at a time and all together, with nullGC itself as the prediction. It found four mistakes: the q of emboss, the texels of uncovered pixels in indirect stages, the z texture rules and the width of a clear. They were fixed on one set of scenes (seed 501). The second set (seed 502) was captured after that and only scored.

| Second set | nullGC, wrong of compared |
|---|---|
| 2 row perspective, lighting (one frame), texgens with emboss last, TEV, blend layers | 0 of 5,744,640 px |
| q texgens | 3 of 2,027,520 px |
| fog, with z textures too, color and z | 0 of 1,536,000 |
| copies, copies with a clear, bytes of the picture | 0 of 1,794,542 |
| the EFB after the clears | 0 of 675,840 px |
| indirect | 7 of 1,351,680 px |
| everything together, color and z / bytes of the copies | 0 of 2,242,560 / 0 of 379,259 |

Most of these pixels are background. Six frames with random lighting stalled the Wii's graphics processor and gave no result, so lighting is thin here. Why they stall is unknown.

## Unknown

Not measured, so nullGC's behavior is a choice:

- the offsets of line and point coordinates. The offset goes to the plus side.
- emboss **before** a regular texgen. The Wii does something else (about 160,000 of 1,013,760 px differ in three scenes), and it is not solved. nullGC treats the order like any other.
- the bytes an EFB copy writes outside the picture, in the rest of a texture block or of a 32 byte line. The Wii's are different.
- why single pixels differ in random scenes: 15 of 2,703,360 px with indirect textures, 121 of 4,055,040 px with q texgens (118 of them in one triangle with coordinates up to 54,000 texels), and 41 of 675,840 px of clipped triangles (one scene, its z is exact). Texture coordinates of clipped triangles are interpolated like positions.
- a texture coordinate plane for q that is 0 at a pixel (taken as 1), and q = 0 at a vertex.
- 1 - 2^-24 on s and t for a vertex with a matrix index or with lit colors from registers, one texture coordinate and one texgen. nullGC leaves them as they are.
- light factors outside the range of a 32 bit float.
- when the transform unit reads its memory. On the Wii a state write right after a draw can still change the last vertices in flight; nullGC draws them with the old state.
- the second color channel, 16 bit z and antialiasing.
- copies and blending of RGB565, copies of z, copies with an odd rectangle, y scale above 256, and the field mode bits. nullGC uses the RGB8 copy steps for RGB565 and keeps its older format table for z.
- fog with the field mask, with a z texture's bias (nullGC adds it before the smallest is picked), with a = 0 and a denominator of 0 (seen once), or with a sum past the exponent range (one case gave 0, nullGC gives the maximum).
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

`tests/gx_wii_test.cpp` replays a selection through the whole pipeline: 64 scenes, 96,884 pixels from `tests/data/gx_wii.bin`. 43 of them (2,132 primitives, 70,718 pixels) were picked at random before any comparison. Two are rows of huge texture coordinates, and 19 are points and triangles from the lighting, texgen and divide captures. No pixel differs. The code before the first rules got 57,285 of 72,301 wrong in the 43. In `NGC_GX_WEBGPU` builds the same scenes also run on the WebGPU backend, which must give every pixel the software renderer gives. The file stores a hash for each pixel, not the pixel. The full captures (about 28 million pixels) are not in the repository.
