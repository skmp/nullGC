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
| texture coordinate offsets of lines and points, texcoord 0 | exact, held out | 0 of 63,098 px (was 16,658); the scenes they were made with 6 of 61,900 and 1 of 62,558 (were 16,159 and 16,974) |
| the same, texcoords 0-7, texture matrices, scales, wrap modes, a constant q | exact, held out | 7 of 63,366, 4 of 36,393 and 3 of 103,023 px (were 18,244, 13,374 and 25,918): one texel off where the coordinate is within 0.01 texel of a texel edge |
| texture coordinates, with and without a divide, q of any sign, 65536 texels and more | exact, held out | 0 of 14,815,400 px |
| normals, lighting, texgens, post transform, emboss | exact, held out | 3 of 1,192,640 points, all three the same EFB cell, which read back white |
| light factors past the 32 bit float range | 1/x of sums exact, held out; products fitted | sums 0 of 10,880 px (was 10,240), the products' scenes 0 of 6,400 (were all wrong), the fit scenes 0 of 10,240 and 0 of 25,600 (were 5,120 and 2,622) |
| emboss before a regular texgen, more than one emboss | exact, held out, but for 8 texgens | 0 of 1,351,680 px (was 58,152); 480 of 25,585 points (was 8,181), all in the 2 frames with 8 texgens; a second set 2,400 of 51,198 points (was 11,428), all with 8 texgens, 0 of the other 46,398 |
| color texgens | exact, held out | 0 of 24,000 points (was 1,179); the scenes they were made with 0 of 24,000 (was 933) |
| 1 - 2^-24 on s and t of one plain texgen | exact, held out | 0 of 58,880 and 0 of 20,480 values in 31 new vertex formats (were 20,480 and 10,240); the scenes it was made with 0 of 20,480 points (was 10,240) |
| filter, lod, wrap | exact given the coordinates | all of the texture scenes above |
| repeat and mirror of sizes not a power of 2 | nearest exact, held out; bilinear not, below | nearest 0 of 307,152 px (was 263,974) and 0 of 288,192; bilinear 4,297 of 158,901 px (was 140,685) and 4,453 of 176,554 |
| mip levels past the 1x1 one, up to 10 | exact, held out | nearest 0 of 479,976 px (was 275,184), linear 0 of 483,168 (was 347,592); a third set 0 of 206,304 and 0 of 213,024 (were 162,792 and 197,568) |
| lod of coordinates that wrap at +-2^17 texels | exact, held out | 0 of 958,464 px, as before; with small textures 0 of 860,672 (was 388,096) |
| CMPR colors | exact, held out | 0 of 262,144 texels, as before |
| TLUT loads and lookups (lines, or-ed base, counts), CI4/CI8/CI14X2 | exact, held out | 0 px in 6 frames of random loads and reads (were 587,854); CI decode 0 in 3 frames (were 146,790) |
| TLUT format 3 | exact, held out (1:1 nearest) | 0 px in 3 frames (were 73,151) |
| preload types 0-3 (nibble order) | exact, held out, I4 to RGBA8 | 0 px but RGBA8 G and B after type 0-2 preloads (odd lines not written, unknown): 86,007 of 12 frames are those (were 437,067 in all) |
| RAM mip chains of any size, I4 to RGBA8 | exact, held out (nearest) | 0 px in 6 frames (were 553,008); a mixed set 0 nearest, 3,604 px with mip linear on sizes not a power of 2 (were 249,902) |
| an EFB copy over a cached texture | exact for fully cached 64x64 textures, held out | 0 px in 3 frames (were 24,576); 0 of 49,152 x 3 texels (were 9,200, 9,196, 9,202); a partly cached one 1,808 (was 2,288), not modeled |
| scissor limit (su pixel 1364), y side | exact, held out | 0 of 4,278 triangles (was 3,750 px wrong); a third set 0 of 1,245 (was 3,610 px) |
| scissor limit, x side | **not known** | 10,984 of 675,840 px of the scenes it was studied with, and 477 of 675,838 of a scene of both sides (was 561), as before |
| denormal and 0 positions and texture coordinates, w = 0 and q = 0 at a vertex, a q plane of 0 | exact, held out | 1 of 30,263 px, one texel of a perspective tile, as before |
| p and q of slivers wider than 26 bits | coverage exact; the coordinate **not known** | 0 of 4,116 px covered differently; 3,043 of them with another texel |
| sample positions other than the center (BP 1-4) | **not modeled** | see below |
| XF 0x1005 bits 0 and 1 (no clipping, no trivial reject), w > 0 | exact, held out (r4) | 1 colour px (2 z) of the held-out set (stock 124,818); a second held-out set 23 colour / 36 z px (stock 56,005), all on lines clipped at the guard band, near or far plane (a line class that differs with 0x1005 = 0 too); 0 coverage px |
| light denominators of 0 or denormal, a light at the eye | exact, held out (r4) | 0 of 1,200 cases (stock 164); the fit sets 0 of 918 (stock 152) |
| a vertex without color 0, normal or texcoord | exact, held out (r3) | color 0: 0 of 18,768 points with an in-frame history (stock 13,283); normal and texcoord 0 of 144 reads (stock 144) |
| LOAD_XF into the matrix memory (0x000-0x0FF) | pairs exact, held out (r4); 5 word loads at 6 and 7 not | 151,264 of 151,552 px of the held-out set (stock 151,203), the same as the frozen rule; the misses are 5 word loads at 6 and 7 and a far off-screen point burst |
| everything under "Unknown" | our choice | - |

## What the counts cover

The texture coordinate and lighting rows are this code run on the saved captures of those measurements, the ones the rules were made with included. The final rules were frozen before 600,723 of these px (divide) and 72,000 of these points (lighting, texgens, emboss) were captured. One scene of 100,258 px was left out: its script makes other triangles now than when it was captured. Two scenes of 4,000 points that write state between points without enough padding differ in 1,997 and 1,996 points, because the transform unit reads its memory late (see "Unknown").

A second round froze the rules that were only fitted, captured new scenes, and had each result checked by a second pass with its own new scenes (the third sets in the table). Where that pass refuted a rule (the 1/x of light products, the odd y copies) the table says so. Those rows count this code replayed on the captured command streams; "was" is the code before these two rounds.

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

Matrix memory (0x000-0x0FF, position and texture matrices) takes a LOAD_XF in word pairs: pair k of an n word load at a goes to (a & ~3) + 2k and the next word, an odd last word is dropped. A single word is lost, an unaligned start lands at the start of its row, and aligned even loads (every SDK load) are exact. Waiting, padding or later draws never make a lost word appear, and normal matrices (0x400) and lights (0x600) take single words (these two from the measurer only; the round 4 verifier did not re-check them). Measured on loads that stay below 0x100; 5 word loads at 6 and 7 don't fit (the hardware acts as if written to row 2), loads running past 0x100 and LOAD_INDX are written word by word in nullGC.

A vertex without an attribute (by the CP VCD, XF 0x1008 agreeing) gets a stale value:

- color 0: the transform unit keeps a ring of 16 color 0 values. Every vertex that carries color 0 writes ring[wp] and advances wp (mod 16), drawn or not (zero area pads count). A vertex without color 0 reads ring[wp], the 16th colored vertex back, and does not advance wp. The FIFO reset (PI 0x3018) sets wp to 0 and keeps the entries. r g b measured, alpha from the ring is our choice.
- normal, texcoord: the last value loaded for it, as texgen sources (measured, r3 h15). Lighting uses the last normal too: the round 3 note said a lit vertex without a normal gave full diffuse (material colour c0a080), which the measurer could not explain with a normal ring, but those frames (p34 seed 11, nrmc / nrma) re-rendered with the last normal match the Wii on every pixel (0 of 10,240 px; a 0 normal, nullGC's old behaviour, gives the ambient only and misses 5,120 px). Not held out on another seed.
- color 1 alone reads a stale constant that changes between sessions; nullGC gives 0. Binormal and tangent were not measured (0).

Positions snap to **1/12 pixel**: `su = floor(12 window)`, clamped to 0..16383, before the scissor offset is subtracted. z is floored and clamped to 24 bits.

## Lighting

All in 12 bits. N is the normal after the normal matrix. It is **not** normalized, its length goes into the factor. L is the light position minus the eye space position.

- Diffuse (function not 0): `(N.L rs(N.N)) rs(L.L)` with the spot bit (bit 10 of the channel control), where rs is 1/sqrt. Without that bit the last factor is `rs(|N.L|)`. Functions 1 and 3 keep the sign, 2 clamps at 0.
- Attenuation (bit 9): p = L.dir (spot) or N.dir (specular), 0 when it is negative. Specular is also 0 when N.L < 0, but not when N.L is exactly 0. c = p rs(L.L) or p rs(N.N).
  - numerator `(a0 + a1 c) + (a2 (p p)) rcp(L.L or N.N)`, 0 when negative
  - denominator, spot: `(k0 + k2 L.L) + k1 (L.L rs(L.L))`; specular: `(k0 + k1 c) + (k2 (p p)) rcp(N.N)`
  - 1/x and 1/sqrt(x) have no special case for 0: 1/+-0 is +-0x1.ffep126 (the table's first entry at the top exponent), 1/sqrt(0) is 0x1.6ap63. A denominator of 0 therefore scales the numerator by about 2^127 instead of saturating (a0 = 2^-126 over k = 0 is a factor of 2), and a light at the eye gets a finite direction. A sum under 2^-126 is +0, its sign dropped (a specular denominator cancelling to a negative denormal lights as +0). Products under 2^-126 keep their sign in nullGC; the data can't tell.
  - past the float range: a product of 2^127 or more is infinity, a sum there stays a number. 1/x of x in [2^126, 2^127) is 0, of x in [2^127, 2^128) about 2^128 / x (a number past the float range, kept until the factor), of infinity 2^128. 1/sqrt of infinity is 2^-64 (fitted on one scene). The 1/x of sums was held out, the product rule comes from 6 frames that refuted the first, frozen rule. The frozen rule had 1/x of infinity as the table's first entry, (4095/4096) 2^128; with the product rule that still leaves 1,280 of those 6,400 px 1 low, so 2^128 was fitted on the same frames and is not held out either.
- A light color byte counts as 256 c / 255. Each light adds trunc(factor color), held to +-255, to an integer sum that starts as the 8 bit ambient color. After every light, 0 to 7, the sum is held to -256..255. A negative sum is 0 at the end.
- The result is `((sum + (sum >> 7)) material) >> 8`. With lighting off it is the material.

## Texture coordinate generation

24 bits, rows as for positions.

- The normalize option multiplies by `rs((s s + q q) + t t)`, with the 12 bit table. A zero vector stays zero.
- Emboss: `s' = add(s, (L.B) rs(L.L))`, t with the tangent. s and t are those of the source texgen before its post transform, **not divided** by the source's q, and the result has q = 1. Emboss has no post transform.
- Where embosses go: with k emboss texgens among the first n, every texgen is first computed as a regular one (an emboss slot uses its own row, 2 rows, and its matrices). Slots 0 .. n - k - 1 keep that. Emboss j (in slot order) is written to slot n - k + j; its source is bits 12-14 of the j-th emboss texgen, its light bits 15-17 of texgen E0 + j, E0 the first emboss slot. One emboss before a regular texgen therefore moves to the last slot, and its own slot shows the regular result of its row. Not solved: an emboss whose source slot holds an emboss result, and 8 texgens with a regular one in slot 7 (the odd vertices of a draw differ).
- Color texgens: s = `c * f32(1/255)` of the 8 bit color, `(c 0x808081) >> 11` in 2^-20 units. Measured with color 0, unlit, in slot 0.
- The transform unit divides by q: what leaves it is `s rcp(q)`, `t rcp(q)` and `rcp(w) q`. When q is 1 this still multiplies s and t by 1 - 2^-24, except for emboss, for color texgens, and for one regular 2 row texgen when the vertex has no colors and no normal (XF 0x1008 bits 0-3 are 0) and no color channel is on (XF 0x1009 = 0). The number of texture coordinates in the vertex, matrix indices and a dual transform don't matter (fitted on 16 vertex formats, held out on 31 others; a position or normal source row and a dual transform's post matrix with a third row other than (0 0 1 0) were not tried).

## Clipping

1. A triangle with all three vertices beyond one side of the view volume is dropped (`z >= 0` for far, strict compares for the others). The test is repeated after the near plane and at the end.
2. Passes run in the order far (`Z < 0` is inside), near (`Z >= -W`), `X >= -2W`, `X <= 2W`, `Y >= -2W`, `Y <= 2W`. Before a pass the clipper stops if no vertex is outside any plane.
3. A pass that cuts starts its output at the crossing that comes back in. A pass that doesn't cut moves the last vertex to the front. The polygon is drawn as a fan from its first vertex. This order matters, because the first vertex anchors the planes.
4. A new vertex between an outside vertex a and an inside vertex b is at `t = da rcp(da - db)`, `p = a (1 - t) + b t`. Its z goes through the window transform like any other.
5. Colors of new vertices are perspective correct: `((ca wa) (1 - t) + (cb wb) t) rcp(w)`. They are cut to 8 bits after every plane.

Culling uses the sign of the snapped area. Zero area triangles are dropped.

XF 0x1005 (r4, every w > 0, finite attributes). The trivial reject is the one above for triangles; a line is rejected when both ends are outside the same plane (guard band, near, far), a point when its vertex is outside any of them.

- bit 1 (no trivial reject): what the reject would drop is drawn completely unclipped, every vertex divided and windowed with the su clamp and setup's z clamp. What it keeps is clipped as with bit 1 clear.
- bit 0 (no clipping): everything the reject keeps is drawn unclipped. The reject still runs, so with bit 1 clear rejected lines and points beyond the guard band are dropped.
- both bits: everything unclipped. Whether the "beyond" tests after the near plane and at the end still run under bit 1 isn't distinguished by the data; nullGC keeps them.
- bit 2 changes the colour (up to 14) and z of some guard band clipped triangles, never coverage. Not modeled.

## Lines and points

- Lines skip the view volume test. They are clipped, both ends are snapped, then the line is widened by the width (1/6 pixel units, so +-width in 1/12) across the minor axis: in y if |dx| > |dy|, else in x.
- With the aspect bit: in y if |dx| > 2|dy|, by half the width. Otherwise in x by the full width.
- The quad is split 012 023, starting at the first end on the minus side, or on the plus side when the line runs toward lower coordinates. Attributes are constant across.
- Points are squares of +-size. The aspect bit does nothing. A clipped point is dropped. A point is the triangles (top left, top right, bottom left) and (top right, bottom left, bottom right), in this vertex order.
- Texture coordinate offsets (BP 0x22 bits 16-18 for lines, 19-21 for points, enabled per coordinate by bits 18 and 19 of its scale register) are 0, 1/16, 1/8, 1/4, 1/2, 1, 1, 1, added after the transform. A line gets it on s only, at the two corners on the plus side when it is x major and runs toward higher x or y major toward lower y, else on the minus side. A point gets it on s of its right corners and t of its bottom corners. Each coordinate n has its own enables (bits 18 and 19 of BP 0x30 + 2n). The offset is in normalized units, added after the texture matrix and the divide by q and before the coordinate's scale, then wrapped as any coordinate. Measured on coordinates 0-7, texture matrices, scales 1 to 1024, clamp, repeat and mirror, and a constant q; range bias and cylindrical wrap were not tried.

## Setup

The sample is the pixel center, 12 p + 6, with a top left rule. Attributes are planes through the triangle's **first** vertex. z and colors are linear in screen space; colors are not perspective correct. The integer formulas, with the rounding of every step and the bit widths, are in `src/gc/gx/setup/setup.h`.

Two properties are easy to miss:

- z and colors are evaluated at the center of a 2x2 quad. The pixel offsets are added with fewer bits. A shallow gradient can give both columns of a quad the same value.
- A texture coordinate that would be a whole number of 1/128 texels comes out one step lower. A bilinear 1:1 copy therefore mixes in 1/64 of the neighboring texel.

The scissor limit: when the scissor box spans su pixel row 1364 (the usual offset of 342 never gets there), a triangle with a vertex at su y 16374 or more (the sample of that row, after the clamp to 0..16383) is dropped whole when, its vertices sorted by x (ties: the lower index first) into L, M, R, M lies above the line L R: `(Ry - Ly)(Mx - Lx) - (Rx - Lx)(My - Ly) > 0`. Otherwise it is drawn as usual. The same in x (the box over column 1364, x 16374) drops, fills or draws triangles by a rule not found; nullGC draws them. `gx_su_lost` in `setup.h`.

The field mask (BP 0x44): bit 0 lets even EFB lines be written, bit 1 odd ones. Masked lines still count for the fog's quad (below). With early z they are tested and not updated, our choice.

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
- RAM mip chains (I4 to RGBA8, any size) are laid out from the lowest set bit of the level 0 size in blocks; levels of sizes that are not a power of 2 overlap and their rows can be closer than the level is wide (GX_PIXEL.md). For powers of 2 that is the usual chain, and levels past the 1x1 one (top) up to 10 are 1x1 levels, texel 0 of one block, at the end of level top plus L - top - 1 blocks while L <= max(top + 1, 3), else at the texture's base address. Levels 11 and up read stale texture cache lines on the Wii; nullGC reads level 10 there. Preloaded textures stop at the 1x1 level (not measured).
- A coordinate that wraps at +-2^17 texels makes the lod jump, the differences are not wrap aware. Most quads across the wrap reach the max lod, so the size of the jump was not measured.
- With mirrored wrap, bilinear and mip linear, the position in the smaller level is halved after the mirroring.
- Repeat and mirror use the size - 1 field as a mask, any size: repeat `i & (n - 1)`, mirror `(i & n ? ~i : i) & (n - 1)`. Bilinear's second texel b: mirror going back (`i & n`) gives max(a - 1, 0), otherwise a + 1; repeat at a = n - 1 gives 0 for sizes that are a power of 2. Repeat at n - 1 with other sizes, and a + 1 = n, read past the texture: what the Wii reads there depends on the memory after it (19,323 px of the held-out set, left out). nullGC takes 0 and n - 1 there. Of the rest the rule leaves 4,312 of 158,901 held-out px unexplained, nullGC 4,297, the scenes the rule was made with 2,802 of 141,548.
- CMPR: 2/3 a + 1/3 b as `(5 a + 3 b) >> 3`, the 3 color mode `(a + b) >> 1`, on the 8 bit expanded endpoints. nullGC already did this.

Only RGBA8 and CMPR textures in RAM were measured for the filter. Every format was decoded 1:1 (RAM and preloaded), with the TLUTs, the preload types and the mip chains of GX_PIXEL.md "Texture memory".

- TLUT memory is the odd half of TMEM as 16384 lines of one entry each; a TLUT load is seen by the next draw without BP 0x66. Preloads and TLUT loads write the same TMEM lines the texture cache uses (the cache tags stay valid, BP 0x66 restores them).
- An EFB copy (texture or XFB) does not touch the texture cache: a texture cached before the copy shows its old texels until BP 0x66. This was measured for fully sampled 64x64 RGBA8 and I8 textures at one address; on the hardware the old texels also go when other textures evict their lines (not modeled). nullGC keeps whole textures cached, so it keeps the old texels for textures that fit their map's cache regions, until BP 0x66 or the next XFB copy **(choice: a bound on the staleness in place of eviction)**, and drops bigger ones at the copy (a choice: opengx's FBO demo copies over 256x256 and 640x480 textures in 32 KB regions every frame and samples them without BP 0x66).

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

- z: if the triangle covers all 4 pixels, the plane at the quad's center. Otherwise the plane at one of the covered pixels, by a fixed table. Both add 1/2 and floor. Covered means after the scissor and after early z. Pixels killed by the alpha test, late z or the field mask count.
- With a z texture: the smallest value of the covered pixels. The value is the texel plus the bias, in add mode plus the floor of the center's z, per pixel. It wraps to 24 bits **before** the smallest is picked. Early z works the same with a z texture.
- a is 0 when its exponent is 0, whatever its mantissa. Products keep their exponent at 255 at most.
- Perspective: `den = (b - (z >> shift)) & 0xFFFFFF`. It **wraps** when z is past b. Then a times `round(2^23 / den)`, from den's top 12 bits. An exact divide does not match. den = 0 gives a 2^127 (the exponent held at 255), not infinity.
- Orthographic: `a z`, with z's top 12 bits. The shift is not used. A product whose exponent is 0 or less is 0.
- Range adjust: K is interpolated between the registers, which are 32 pixels apart. It is 1 at the center. K = 0 acts as 1/4096, which is 1/16 of the last unit of the 4.8 number.
- After the range product ze's exponent is held at 0 or more, the mantissa kept, and exponent 0 with a fraction of 0 is 0. c of exponent 0 keeps its mantissa.
- The difference `ze - c`: a carry out of exponent 255 gives 0. When ze and c have the same sign, so that the magnitudes subtract, and the difference's exponent drops below 0, the result is 2047 if positive, 0 if negative.
- Type 0 is no fog.
- Types 1, 2 and 3 are all linear. The exponential ones use a 256 entry table.
- The 8 bit factor F blends as `F9 = F + (F >> 7)`, `(c (256 - F9) + fog F9 + 128) >> 8`, on r, g and b.

## Blend and dither

- `min(255, (s fs + d fd) >> 8)`, one sum, **not rounded**. A factor f is used as `f + (f >> 7)`.
- The subtract bit (BP 0x41 bit 11) **does nothing**, with any factors, blending on or off. This is a surprise, because public register lists call it subtract. Two independent checks on the console agree, and nullGC follows them. A game that uses the bit has not been tried.
- Dither for RGBA6: `(v + m - (v >> 6)) >> 2`, m = 0 2 / 3 1.

## EFB copies

In this order:

1. Vertical filter on r, g, b: `((p (c0 + c1) + t (c2 + c3 + c4) + n (c5 + c6)) >> 6) & 511`, then at most 255. Without the clamp bits the lines above and below are the EFB's, outside the rectangle. An odd height reads some stale lines (below).
2. Gamma, for texture copies too. Selection 3 is 2.2, the same as 2.
3. y, u, v.
4. The source grid, through the ring (below).
5. Texture: the 2x2 box averages the stored bytes (y u v, not r g b), cut. XFB: u and v are `(left + 2 even + odd) >> 2`, and the first pair uses its even pixel as left.
6. XFB y scale: output line i is at `t = i s` and lerps the bytes of source lines `t >> 8` and the next one. There are `(h - 1) 256 / s + 1` lines.
7. XFB field mode (bits 12-13): 0 writes every output line, 1 none, 2 the even ones (0, 2, 4, ...), 3 the odd ones, one stride apart. The y scale and the ring are those of all lines.

**The ring.** The copy unit keeps 2 tiles of 16x16 pixels, 4 bytes each, and never clears them. A copy reads a grid of whole output blocks (twice that with the box filter); an XFB copy its width rounded up to 16, by h lines. The grid is walked in 16x16 tiles, strips of 16 columns from the left, each strip from the top, and tile n of the copy uses ring tile n & 1. A grid pixel inside the rectangle is stored in the ring, one outside it takes the ring's value. So the bytes a copy writes past the picture, the rest of a texture block or of the 16 pixel XFB line, are pixels an earlier tile or copy left there. A ring pixel holds r g b a after the filter and gamma, or y u v a for the formats that store y; for XFB the even pixel is (y, u, v, a) with u and v already the averages above, the odd one (y, 0, 0, a). The same walk explains the picture bytes of box copies of odd width or height. An XFB copy of odd width takes the last pair's chroma from the EFB pixel right of the rectangle. What the ring holds at power on is not known (nullGC: 0).

**Odd rectangles.** A copy from an odd x reads from x & ~1, and column min(w, 16) - 1 of the grid is not stored (it takes the ring's). Odd y is not modeled (see "Unknown").

**Odd heights with a vertical filter.** The filter reads lines as if from a line buffer that is not refilled. Let ts be the first row of the last 16 line tile ((h - 1) & ~15), t = h - ts its lines, n = (t + 1) / 2, and j the column counted from x & ~1:

- With the bottom clamp, row ts reads line y + ts - 2 above, not y + ts - 1. Not when the top clamp is set too and ts = 0.
- With the top clamp and ts = 0, the last row reads itself below, in every column.
- Otherwise, when n is even, the last row reads below from line y + ts - 2 (bottom clamp) or y + ts - 1 (no bottom clamp), at column x + j + 4. This applies to the columns with j & 15 in 0, 1, 4, 5, 8, 9 and (j & ~1) + 5 < w (the width rounded up to even for XFB). Exception: in texture copies with n = 8, pair 0 of a 16 pixel strip (j & 15 < 2) reads the stale line only when ts = 0, or ts = 16 in strip 0. XFB copies read it for every n. The other columns and odd n read the usual lines.

XFB copies do this before y u v, the same as texture copies. This is the colour copy rule (EFB formats 0 and 1). Z copies and format 2 copies read the usual lines **(choice, not measured)**; see Unknown.

**Write order.** A texture copy writes its blocks in strips 16 pixels wide, from left to right. Each strip goes through its block rows from top to bottom, and each block row of a strip from left to right. With a stride smaller than a block row, the rows overlap and the last write stays. Measured with 4 pixel wide blocks (RGBA8, RGB565); nullGC uses 16 pixel strips for 8 pixel wide blocks too.

A clear (bit 11) starts at x & ~1, and its width is rounded **up to a multiple of 4**. An even height clears the rectangle's lines. An odd height clears in tiles of 16 lines from y, all whole but the last. In the last one (t lines, n = (t + 1) / 2 rows of 2 lines), with the bottom clamp (bit 1) rows 0 to n - 3 are whole and rows n - 2 and n - 1 only clear the pixel pairs p (counted from x & ~1) with p + n + 1 even; without it rows 0 to n - 2 are whole and row n - 1 clears the pairs with p + n even. The second line of row n - 1 is the line below the rectangle. z is cleared the same way. The top clamp, the filter and the copy kind don't matter. In RGBA6 the stored values are the clear color's top 6 bits.

A clear from an odd y with an even height h (n = h / 2, pairs p as above) never clears line y and line y + h - 1. With h >= 18 it clears lines y + 1 to y + h - 2. With h <= 16 and no bottom clamp, it clears lines y + 1 to y + h - 2 whole, and on lines y + h - 1 and y + h the pairs with p + n even. With h <= 16 and the bottom clamp, it clears lines y + 1 to y + h - 4 whole, and on lines y + h - 3 and y + h - 2 the pairs with p + n + 1 even. For h = 2 those are lines y - 1 and y. nullGC clears z with the same shape (z was not read back).

Bits 4-6 of BP 0x52 are the texture format. In the first four (I4, I8, IA4, IA8) bit 3 stores red instead of y. Bits 15 and 16 do nothing. Texture copies with field mode bits blocked the Wii's graphics processor (nullGC ignores the bits).

| Pixel unit | nullGC against the captures |
|---|---|
| TEV, held out | 0 of 1,351,648 px |
| blend, logic ops, dither, held out | 0 of 2,027,472 px |
| TEV lerp and alpha blend, every combination of inputs | 0 of 12,164,832 px |
| TEV and blend, the scenes the rules were made with | 0 of 7,434,064 px, without two scenes that read undefined color channels |
| fog, held out (h2) | 0 of 3,717,032 px |
| fog, the other scenes | 0 of 14,294,704 px, without f15 and scenes with readbacks in another format |
| fog f15, register corner cases | 0 of 208,640 px (was 1,280) |
| fog with the field mask, held out | 0 of 817,824 px (was 577,704); the scenes it was made with 0 of 2,827,387 (was 2,409,564) |
| fog with a z texture's bias, held out | 0 of 658,558 px, as before |
| fog a = 0 (exponent 0) | 0 of 61,424 px (was 25,592) |
| fog corners: den = 0, exponents past 255, tiny differences, K = 0, type 0, held out | 0 of 1,679,200 px (was 171,940), and 0 of 337,888 in a scene aimed at the corners (was 54,332) |
| fog corners, the scenes they were made with | 0 of 3,817,864 px (was 355,744) and 0 of 1,679,200 (was 197,684) |
| fog with field mask 0 | no line written, as nullGC; the control half 0 of 168,948 px (was 3,968) |
| fog, all the scenes of these rules together | 0 px wrong (was 3,343,012) |
| a second, independent set of scenes (TEV, blend, fog) | 0 of 7,434,064 px |
| copies, held out | 0 of 968,484 bytes, 25 of 280 copies read a line outside the EFB and are left out |
| copies, the independent set's 720 | 0 of 2,478,893 values |
| copies, bytes past the picture (the ring), held out | 160 of 85,306 bytes (was 81,882), the picture 0 of 726,156. The 160 are ring values from the previous frame, which our harness boots anew; against the rule with the ring 0 at each frame: 0 of 811,462 |
| copies, bytes past the picture, the scenes the rule was made with | copy, clear and mixed scenes of seeds 501 and 502: 2,951 of 356,352 bytes (was 338,348), 0 when each frame starts with the ring 0; p3 to p6 0 of 66,752 (was 43,975) |
| copies, field mode | 0 of 8,064 picture bytes and 0 of 2,688 others (were 3,488 and 2,688); held out in the sets below, mode 1 writes nothing there too |
| copies, held out again (4 sessions), even x, not an odd height with a vertical filter | 0 of 385,129 picture bytes (was 35,283), 10 of 48,682 others (was 41,781): ring values that an out of scope copy left |
| clears from an odd x, odd heights, held out | the EFB after them 0 of 4,055,040 px (was 2,910) |
| copies from an odd x | odd x scenes (p7, even y): 322 of 21,844 picture bytes (was 2,746); held out: XFB exact, texture copies 188 of 123,048 picture and 214 of 13,960 other bytes (were 74,617 and 12,153) |
| copies of odd height with a vertical filter | **not known**: 4,241 of 172,417 picture bytes (was 20,746), and 1,833 of 55,569 from an odd x too (was 45,940) |
| copies of odd height with a vertical filter, the stale lines (r3, held out: hr3 9301 parts 0-2, and 9302 part 0 from the verifier) | 9301: 7 of 183,597 picture bytes and 18 of 30,559 others (were 5,535 and 462). 9302: 301 of 51,696 and 165 of 7,443 (were 1,467 and 325). nullGC now equals the rule on every byte of these categories; what is left is the rule's own residual (278 + 164 of it are an XFB copy from an odd x in field mode 3) |
| texture copies with a stride smaller than a block row (r3 ovl2 8102 and 8103, held out) | 0 of 11,776 bytes (was 2,812) |
| clears from an odd y, even h (r3 oy 3202 f0 f1, oy 3203 f0, clr 3103 and 3104 RGBA6, held out) | the readback copies 0 of 5,898,240 r g b a values (were 35,686 in oy, 11,936 pixels; 7,380 in clr) |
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

- texture coordinate offsets of lines and points with range bias or cylindrical wrap, and with a q that is not constant.
- an emboss whose source slot shows an emboss result, an emboss in slot 0, a source after the emboss, and 8 texgens with a regular one in slot 7 moved by an emboss. There every other vertex of the draw is wrong in the moved emboss slots (k = 1: slot 7 on the even vertices; k = 2: slot 6 on the odd and slot 7 on the even ones), by the order of the vertices, not their x (2,400 of 51,198 points of the held-out set). What those vertices hold is not found: no neighbour vertex, other source, light, row or matrix gives it. nullGC applies the placement rule to them as well.
- color texgens from color 1, in other slots than 0, from lit channels, with a dual transform.
- products under 2^-126 in the lighting unit (their sign); light factors past the float range with more than one light or other state per vertex (the scenes had one light and constant state).
- when the transform unit reads its memory. On the Wii a state write right after a draw can still change the last vertices in flight; nullGC draws them with the old state.
- the second color channel. 16 bit z and antialiasing: see GX_PIXEL.md, EFB formats.
- blending of RGB565, y scale above 256, texture copies with field mode bits, whether field mode 1 walks the ring. RGB565 and z copies: see GX_PIXEL.md, EFB formats.
- XF 0x1005 with w <= 0 (never measured, a suspect for the wedges below; nullGC windows those vertices too) and bit 2.
- the colour of lines clipped at the guard band, near or far plane: up to +-2 per channel along part of their length, with any 0x1005 (also 0).
- LOAD_XF of 5 words at 6 or 7, matrix loads that run past 0x100, LOAD_INDX into the matrix memory.
- a vertex without color 0 when the VCD and XF 0x1008 disagree, the alpha it reads, binormals and tangents, color 1 alone; whether the vertices of a draw cut off by a FIFO reset write the ring.
- whether a vertex skipped by an all ones position index (GX_CP.md) writes the color 0 ring or sets the last normal / texcoord. nullGC drops it before the transform unit, so it does neither.
- copies from an odd y. The fitted rule (one line lower in the first tile row, the last row of it not stored) failed its held-out set: texture copies with the identity filter follow it (0 of 32,959 picture bytes), with a vertical filter tile row L - 2 differs (855 of 134,351), and XFB copies don't follow it at all (19,021 of 51,636). nullGC has no odd y rule. Odd y with an odd height blocked the Wii's graphics processor six times.
- z copies with an odd height and a vertical filter: nullGC reads the usual lines, not the stale ones (not measured; the z copy takes the colour path, so the stale lines may apply). Format 2 copies: the same (GX_PIXEL.md).
- a lit vertex without a normal on another seed (the last normal rule above was checked on one seed's frames only).
- odd heights with a vertical filter, past the rule above: in texture copies with n = 8 and ts >= 32, pair 0 of a last strip 8 to 10 px wide is sometimes stale (not by ts, width or x). A few bytes of other held-out copies are also unexplained (9301 part 2: 5 + 18 bytes; 9302 part 0: 14 bytes of texture copies, 10 from an odd x).
- the filter's line -1 (y = 0 without the top clamp) and line 528 (y + h = 528 without the bottom clamp). Line -1 comes from a line buffer. Pixel j >= 4 reads the copy's own last line at x + j - 4, and pixel j < 4 reads the previous copy's last line at its last 4 columns. But within each group of 4, the two pixel pairs come swapped in 25-50% of the copies, by a rule that is not known. Line 528 is not EFB data and is different between two identical copies. nullGC reads the nearest EFB line for both.
- the write order of texture copies with 8 pixel wide blocks, and of XFB copies whose stride is smaller than a line.
- texture copies from an odd x: some copies of 13 or 24 px width shift tile rows 1 and later by 4 px (seen with x at 3 and 13-15 mod 16). XFB copies from an odd x follow the rule.
- whether the clear of RGBA6 clears alpha (only r g b and z were read back). Clears from an odd y with an odd height (they block the Wii's graphics processor), with w = 1, and in z (nullGC uses the color's shape).
- the field mask's effect on early z: nullGC tests masked lines and does not update them. Field mask 0 writes no line.
- what bilinear reads past the size of a texture that is not a power of 2 (it changes from one session to the next), and the second texel of repeat at n - 1 there. nullGC takes texel 0 and n - 1. The other 4,312 and 4,453 px of the held-out sets repeat exactly when the same stream is sent again; their whole 2x2 footprint comes from another texture of the scene, as if the texture cache aliased. Not modeled.
- mip levels 11 and up (the Wii reads stale texture cache lines), and levels past the 1x1 one of preloaded textures.
- CI and CMPR mip chains (they differ from the rule above on the Wii), preloaded chains, mip linear between levels of sizes that are not a power of 2 (3,604 px).
- the preload count width, the destination wrap near 0x7FFE0 / 0xFFFE0, odd destinations of types 0-2, the class of CI4 and CMPR (nullGC: the 4 bit one, as I4).
- the texture cache geometry: where lines of other sizes, formats, regions and mip levels go, associativity, replacement. Seen for one 64x64 RGBA8 texture in 32 KB regions: block (bx, by) at line bx & 7 | (by & 7) << 3 | (bx >> 3) << 6 | (by >> 3) << 8, AR in even, GB in odd; a type 0 preload or a TLUT load over those lines replaces the cached texels (2,037 + 4,075 + 4,096 px of a held-out frame, 40,850 px of 4 frames, not modeled); a cache fill of an RGBA8 texture on map 4 (odd region 0xA0000) wrote TLUT lines 0x1000 and up, and CI14X2 lookups there read the GB word (x & 1) 3 + (y & 1) 12 of the block (16 px, after the fact). A copy over a partly cached texture shows a mix of old and new texels (1,808 px), with a footprint no line model explains yet.
- p and q of slivers that need more than 26 bits: coverage matches, the texture coordinate does not (3,043 of 4,116 px); not fitted. Frames of 1,500 such slivers did not finish on the Wii.
- infinities and NaN, an all zero homogeneous position, huge finite positions, denormal colors and normals. Denormal and 0 positions and texture coordinates, w = 0 and q = 0 at a vertex and a q plane of 0 along a column match nullGC (1 of 30,263 px, one texel).
- what the hardware does past its own internal widths.

Timing or cache, not arithmetic (nullGC does not model it):

- 15 of 2,703,360 px with indirect textures. A second capture of the same scenes on the Wii differs from the first in 5 px, so the result is not deterministic. Mostly the single covered pixel of the last quad of a triangle. With exponents up to 63 and coordinates up to 2^15, 5,721 and 5,757 of 943,488 px differ, every one of them the previous tile's indirect texel in the first draw after the indirect map moved. nullGC rendered with that texel gives all of them. Invalidating the texture cache (BP 0x66) does not remove it.
- one line, (7911, 8214) to (7805, 8292) in 1/12 pixel, width 8, aspect bit on, where the Wii drops one of its two triangles. Drawn alone, shifted or perturbed (about 1,700 lines) it is always drawn; in its scene the drop repeats. A line drawn right after a point (3 px) looks the same.

Known and not modeled:

- A bump alpha source in TEV stage 0 misplaces quads on the console. nullGC draws them in place.
- Other sample positions are **partly measured**: BP 1-4 move the sample, and captures x3, x4 and a2 show where axis-aligned edges fall then. Sloped edges and some ties are unexplained, attributes were not measured. nullGC always samples the center.
- The x side of the scissor limit. Every pixel that differs is inside a box around a triangle edge that crosses su pixel 1364 or more, with the box over that column and a vertex at x 16374 or more. Of 3,123 such triangles 1,415 were dropped, 1,692 drawn, 7 partly, 6 filled the box and 3 had extra pixels; the y side's rule gets 411 of them wrong, transposed 299, and no key of the vertices found so far does better. Fills only came with vertices clamped to x 16383. A triangle in both boxes is drawn. A 14 bit quad counter of the edge walk is a guess (12 x 1365 = 16380). Clipped polygons in the y box were not tried either.
- 121 of 4,055,040 px with q texgens (118 in one triangle) and 41 of 1,044,480 px of clipped triangles, unchanged. Both probably come from the attributes of a clipped vertex.
- A texture coordinate a hundredth of a texel or less from a texel edge can floor to the other texel (14 px of the line and point offset scenes).

Hardware notes:

- The Wii's graphics processor stopped finishing frames for good during these measurements; the monitor's reset did not bring it back, it needs a power cycle. Suspects: a dual transform with the post matrix's third row (0 0 0 1), one texgen, points (the first frame that did not finish); texture copies with field mode bits; frames with texture coordinates of infinity or NaN. Avoid them. Copies from an odd y with an odd height (h = 1 too) blocked it six times and an emboss setup with 3 embosses, one of them the source of another, once; the reset recovered it those times. A frame of 1,500 slivers did not finish twice and the reset recovered it. The second round of measurements ran with every draw padded by repeated vertices before a state write, a health frame after any frame that did not finish, and none of the suspects; nothing stuck.
- `hw-tests/wii/gxk.c` flag 16 pulses the Hollywood graphics reset (HW_RESETS bits 12 and 13) before the usual reset, when HW_AHBPROT bit 31 gives the PPC that access (under the Homebrew Channel the monitor reads AHBPROT FFFFFFFF and RESETS 07FFFFFF). It is the next thing to try on a stuck graphics processor before a power cycle. It was never needed, so it is **untested**.

## How it was measured

The resident monitor (`hw-tests/wii`) drew scenes of random primitives, each in its own scissor tile, and read the EFB back. Scenes contain 0.3 to 900 pixel triangles, edges that go through sample points, slivers, perspective, random viewports, matrices and scissor offsets. z was read with 23 bits.

`tests/gx_wii_test.cpp` replays a selection through the whole pipeline: 64 scenes, 96,884 pixels from `tests/data/gx_wii.bin`. 43 of them (2,132 primitives, 70,718 pixels) were picked at random before any comparison. Two are rows of huge texture coordinates, and 19 are points and triangles from the lighting, texgen and divide captures. No pixel differs. The code before the first rules got 57,285 of 72,301 wrong in the 43. In `NGC_GX_WEBGPU` builds the same scenes also run on the WebGPU backend, which must give every pixel the software renderer gives. The file stores a hash for each pixel, not the pixel. The full captures (about 28 million pixels) are not in the repository.
