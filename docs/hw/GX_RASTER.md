# The GX rasterizer, as measured

From clip space to pixels: the transform unit's arithmetic, clipping, the triangle setup, the per pixel values and the texture filter. `src/gc/gx/xf`, `src/gc/gx/setup` and `src/gc/gx/tex` implement what is described here, and every renderer uses them or the same integers.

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

## Unknown

Not measured, so nullGC's behavior is a choice:

- texture coordinates of clipped triangles and the offsets of line and point coordinates. They are interpolated like positions, and the offset goes to the plus side.
- projected texture coordinates (q other than 1). They use the same planes, with s/w and q/w.
- texture coordinates with a divide from 65536 texels up. nullGC wraps and halves them by s/w (scaled as in setup.h), which is a guess.
- lit colors and the lighting arithmetic, which stays IEEE single. Lit colors are converted to 8 bits the way vertex colors are.
- alpha, the second color channel, 16 bit z and antialiasing.
- mip levels past the 1x1 one. nullGC stays at the last level.
- w = 0, infinities, NaN and denormals.
- what the hardware does past its own internal widths.

Known and not modeled:

- Other sample positions are **partly measured**: BP 1-4 move the sample, and captures x3, x4 and a2 show where axis-aligned edges fall then. Sloped edges and some ties are unexplained, attributes were not measured. nullGC always samples the center.
- The scissor limit in the table. A guess is a 14 bit limit, 12 x 1365 = 16380. The usual 342 offset never gets there.
- One line, (7911, 8214) to (7805, 8292) in 1/12 pixel, width 8, aspect bit on. The Wii drops one of its two triangles.

## How it was measured

The resident monitor (`hw-tests/wii`) drew scenes of random primitives, each in its own scissor tile, and read the EFB back. Scenes contain 0.3 to 900 pixel triangles, edges that go through sample points, slivers, perspective, random viewports, matrices and scissor offsets. z was read with 23 bits.

`tests/gx_wii_test.cpp` replays a selection through the whole pipeline: 45 scenes, 80,318 drawn pixels from `tests/data/gx_wii.bin`. 43 of them (2,132 primitives, 70,718 pixels) were picked at random before any comparison. The other two are rows of huge texture coordinates, added with the rule for them. 4 pixels differ, all with a texture divide. The code before these rules got 57,285 of 72,301 wrong in the 43. In `NGC_GX_WEBGPU` builds the same scenes also run on the WebGPU backend, which must give every pixel the software renderer gives. The file stores a hash for each pixel, not the pixel. The full captures (about 28 million pixels) are not in the repository.
