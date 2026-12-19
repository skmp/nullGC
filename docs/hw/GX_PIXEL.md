# GX arithmetic, step by step

The exact operations of the GX units, in the smallest form we know. [GX_RASTER.md](GX_RASTER.md) says what each unit does, how it was checked, and what is not known. [COMMANDS.md](../fpga/COMMANDS.md) 6.8 and 6.9 list the bit widths.

**Measured on one Wii. No GameCube has confirmed any of it.** Lines marked **(choice)** were not measured. They are what nullGC does.

Notation: `>>` floors, `~` is the ones' complement, `bits(v)` is the number of bits up to the leading one, `x[a:b]` are bits a down to b. "Cut" drops low bits toward 0.

## Reciprocals

There are five, and none of them is an exact divide.

| Where | Method | Result |
|---|---|---|
| 1/w and 1/q, transform unit | 64 entry table, one Newton step | 24 bits |
| 1/area, setup | the same table, one more bit kept | 25 bits |
| 1/q, every pixel | 32 entry table, one Newton step | 21 bits |
| 1/x and 1/sqrt(x), lighting | plain tables, 2,048 and 4,096 entries | 12 bits |
| 1/den, fog | plain table, 2,048 entries | 13 bits |

### 1/w and 1/area

`a` is the mantissa as 1.24, 25 bits. s is 14 for 1/w and 13 for 1/area.

    i = a[23:18] , x = a[17:10]
    g = (A[i] 256 - (A[i] - A[i+1]) x) >> 8        15 bits
    d = (2^39 - 1 - a g) >> s                      signed , small
    r = (g << (23 - s)) + ((g d) >> 16)

r is never above the true value, so 1/1.0 is 1 - 2^-24. A[64] is 16384.

    32766 32262 31774 31299 30839 30392 29958 29536 29126 28728 28338 27961 27593 27235 26885 26545
    26213 25889 25575 25265 24965 24672 24384 24104 23831 23562 23300 23044 22794 22549 22310 22074
    21844 21620 21399 21183 20971 20762 20560 20360 20164 19972 19784 19599 19418 19239 19064 18892
    18724 18557 18395 18236 18077 17924 17772 17622 17476 17331 17188 17049 16912 16776 16644 16512

### 1/q in a pixel

`m` is the top 21 bits of |q|.

    i = m[19:15] , x = m[14:8]
    g = (B[i] 128 - (B[i] - B[i+1]) x) >> 7        13 bits
    d = ~(m g >> 11)                               13 bits , signed
    R = (g << 8) + ((g d) >> 14)                   21 bits

R is floor(2^41 / m), or one less for 22% of the mantissas. B[32] is 4096.

     8190  7942  7709  7488  7280  7084  6897  6720  6552  6392  6240  6096  5956  5824  5697  5576
     5460  5348  5241  5140  5040  4945  4853  4765  4680  4599  4519  4442  4368  4296  4228  4160

### 1/x and 1/sqrt(x) in the lighting

1/x is indexed by the top 11 mantissa bits, 1/sqrt(x) by those and the low bit of the exponent. Every entry was measured, and every entry is below the true value: 1/1 and 1/sqrt(1) are 4095/4096. `src/gc/gx/xf/xf_lu.cpp` stores them as short lines (base and slope) that give every entry exactly. How the chip stores them is not known.

### 1/den in the fog

`R = round(2^23 / dm)`, dm = 2048 to 4095. It fits a 256 x 16 bit ROM with a 9x3 product (`fpga/model/mdl_fog.cpp`).

## Float units of the transform

Two units, 24 and 12 bit mantissas (n below). Nothing rounds to nearest.

- `mul`: the product, cut to n bits.
- `add`: both operands cut to 2 bits below the larger one's last bit, added, cut to n bits.
- 24 bits: positions, projection, viewport, texture matrices.
- 12 bits: normals, light directions, all of lighting, the dot product of emboss. Inputs are cut to 12 bits first, matrix and light words too.
- A row is `add(add(x m0, y m1), add(z m2, m3))`. A dot product is `add(add(x x', y y'), z z')`.

## Lighting

Every step is in the 12 bit unit and in the order of the brackets. N is the transformed normal, not normalized. rs is 1/sqrt(x), rc is 1/x.

    L = light position - eye position
    nl = N.L , l2 = L.L , n2 = N.N
    dif = (nl rs(n2)) rs(l2)                 spot bit (10) set
    dif = (nl rs(n2)) rs(|nl|)               spot bit clear
    function 0 : dif = 1 , 2 : negative -> 0 , 1 and 3 : signed

    spot :      p = L.dir , v = l2
    specular :  p = N.dir , v = n2 , p = 0 when nl < 0 (kept when nl is 0)
    p = max(p , 0) , c = p rs(v)
    num = (a0 + a1 c) + (a2 (p p)) rc(v)     negative -> 0
    den = (k0 + k2 l2) + k1 (l2 rs(l2))      spot
    den = (k0 + k1 c) + (k2 (p p)) rc(v)     specular
    f = (dif num) rc(den)                    attenuation bit (9) set , else f = dif

A den of 0 gives a huge reciprocal, and 0 times it is 0.

Past the f32 range (pin/xf r2; the reciprocal of sums held out, products fitted on 6 frames, not held out):

    mul : a product with an exponent field of 254 or more (>= 2^127) is inf ; a sum there stays a number
    rc(x) : the table's mantissa , exponent field (253 - e) & 255 , e = x's field
            x in [2^126 , 2^127) : 0 ; x in [2^127 , 2^128) : m 2^128 (past f32 , kept wide until f) ; inf : 2^128
            (inf : the frozen rule's (4095/4096) 2^128 is 1 low in 1,280 of the 6 frames' px ; 2^128 fitted on them)
    rs(inf) = 2^-64                          (fitted on one frame , 40 px)

The rest is integer:

    sum = ambient                            8 bits
    for each light , 0 to 7 :
      t = f (256 color / 255)                12 bit mul , then cut to an integer , held to -255 .. 255
      sum = sum + t                          held to -256 .. 255
    sum = max(sum , 0)
    out = ((sum + (sum >> 7)) material) >> 8

## Texture coordinates

In the transform unit, 24 bits:

    s , t , q = rows of the texture matrix
    normalize : each one times rs((s s + q q) + t t)
    color :  s = c f32(1/255) = (c 0x808081) >> 11 in 2^-20 units          c the 8 bit color
    emboss : s' = s + (L.B) rs(L.L) , t' with the tangent , q = 1
    out : s rcp(q) , t rcp(q) , W = rcp(w) q

    k embosses among n texgens , E0 the first emboss slot :
      every slot as a regular texgen first (an emboss slot : its own row , 2 rows , its matrices)
      slots 0 .. n - k - 1 keep it
      slot n - k + j = emboss j : source bits 12-14 of the j-th emboss , light bits 15-17 of texgen E0 + j

The multiply by rcp(q) happens for q = 1 too, where it is 1 - 2^-24. It does not happen for emboss and color texgens, and not for one regular 2 row texgen when XF 0x1008 bits 0-3 (vertex colors, normal) and XF 0x1009 (color channels) are 0 (held out on 31 more vertex formats). Emboss reads its source before the post transform, s and t not divided by the source's q.

Lines and points add `(0 1 2 4 8 16 16 16)[sel] / 16` to each texture coordinate n whose scale register has the enable (BP 0x30 + 2n bit 18 lines, 19 points), after the texture matrix and the divide by q, before the scale: a line to s of the 2 corners on the plus side when x major and dx >= 0 or y major and dy < 0, else of the minus side; a point to s of its right and t of its bottom corners. A point is drawn as (top left, top right, bottom left) and (top right, bottom left, bottom right).

In the setup, for s (t is the same). n is the texture size:

    the three W are scaled by one power of 2 (the largest exponent) into [0.5 , 1)
    Q = floor(W 2^24)
    T = floor(s 2^20)                        36 bits , wraps , 0 when |s| < 2^-21
    B = T n                                  38 bits , wraps
    K = 14 - max(0 , floor(log2(max |B| 2^-20)) - 9)    7 at least , |B| is ~B when negative
    h = min(15 , K + 2)
    S = ((B >> (20 - h)) floor(W 2^25)) >> (25 + h - K)

S and Q of the three vertices make two planes. In every pixel, p and q are the plane values in 1/2 units:

    if q < 0 : q = ~q , and P = ~P below
    e = bits(q) , m = the top 21 bits of q , R from the table above       q = 0 counts as 1 (choice)
    P = (p R) >> 19
    coordinate = P >> (K' + e - 30)          K' is K , 8 when K is 7
                                             the low 25 bits , signed , 1/128 texels

## Texture wrap

    repeat :  i & (n - 1)                    n the level's size , any 1 .. 1024 , the size - 1 field as a mask
    mirror :  (i & n ? ~i : i) & (n - 1)
    clamp :   0 .. n - 1
    bilinear second texel : repeat a == n - 1 ? 0 : a + 1 , mirror (i & n) ? max(a - 1 , 0) : a + 1 , clamp wrap(i + 1)

Repeat at n - 1 for sizes not a power of 2, and a + 1 = n, read past the texture on the Wii (choice: 0 and n - 1).

## Mip levels

    nearest : L = (lod + 16) >> 5 ; linear : L = lod >> 5 and L + 1 , weight lod & 31
    top = the 1x1 level ; levels 0 .. top one after another
    top < L <= 10 : a 1x1 level (texel 0 of one block) at
        the end of level top + (L - top - 1) blocks     L <= max(top + 1 , 3)
        the texture's base address                      else
    L >= 11 : stale texture cache lines on the Wii ; level 10 (choice) . preloaded (tmem) textures stop at top (choice)

## Setup planes

The formulas are at the top of `src/gc/gx/setup/setup.h`, with each rounding. In short: the sample is the pixel center in 1/12 pixels. The weights are cut at 2^-15, slopes have 15 fraction bits (colors 31 for the constant), and planes start at the first vertex.

The scissor limit, y side (`gx_su_lost`), su clamped to 0 .. 16383, box = the scissor registers:

    box y0 <= 1364 <= box y1 , max y >= 16374 , and not the x case below :
      sort the vertices by x (ties : lower index first) into L M R
      s = (Ry - Ly) (Mx - Lx) - (Rx - Lx) (My - Ly)
      s > 0 : the triangle is lost whole
    box x0 <= 1364 <= box x1 , max x >= 16374 : drops , fills or draws by a rule not found ; drawn (choice)

## TEV

a, b, c are the low 8 bits of their source, d is 11 bits signed.

    l = (a << 8) + (b - a) c + (c >= 128 ? b - a : 0)                     16 bits
    scale 1 2 4 (n = 0 1 2) :  ((d + bias) << n) + (((+-l << n) + 128) >> 8)
    scale 1/2 :                (d + bias +- (l >> 8)) >> 1
    compare :                  d + (a op b ? c : 0)
    then 0 .. 255 (clamp) or -1024 .. 1023

- The last stage gives its low 8 bits, also to the alpha test.
- The constants k/8 are 255 223 191 159 128 96 64 32.
- A z texture adds in 24 bits and wraps. An 8 bit z is the texel's alpha, 16 bits are alpha and red (red low), 24 bits are r, g, b (b low).

## Indirect texturing

    offset o = texel >> (0 3 4 5)            formats of 8 5 4 3 bits , plus the bias (-128 , or 1 for the short formats)
    bump alpha = the texel bits under it , at the top of 8 bits (8 bit format : texel & 0xF8)
    matrix :  D = (m0 o.s + m1 o.t + m2 o.u) 2^(e - 20)                   floor , e has 5 bits
    dynamic : D = (c o) 2^(e - 20)           c = the coordinate >> 5 , its low 11 bits , signed
    result = wrap(coordinate) + D + (the last stage's , with add previous)     25 bits , wraps

Coordinates and D are in 1/128 texels. Indirect stages give texels for all 4 pixels of a quad, covered or not. Stages that name an indirect stage past the count read 0 (choice).

## Fog

One factor for a 2x2 quad. Numbers are `m 2^(e - 138)` with m of 12 bits. a is 0 when its e is 0, c only when e and m are. Products are cut to 12 bits, their exponent held at 255.

    z : the plane + 1/2 , floor , at the quad's center if all 4 pixels are covered , else at one covered pixel
        (covered mask 1 - 14 : pixel 0 1 0 2 0 1 0 3 0 1 1 2 2 3) ; covered : after the scissor and early z ,
        the field mask , alpha test and late z don't take pixels out
    perspective :  den = (b - (z >> shift)) & 0xFFFFFF , ze = a / den with the table above (top 12 bits of den)
                   den = 0 : ze = a 2^127 , the exponent held at 255
    orthographic : ze = a z                  the top 12 bits of z , no shift , 0 when the exponent is 0 or less
    range adjust : ze = ze K                 K 4.8 , lerped , 0 acts as 1/4096 (1/16 of 4.8's last unit)
    then ze's exponent is held at >= 0 (m kept) , and e = 0 with m = 2048 (fraction 0) is 0
    f = ze - c                               11 bits , held to 0 .. 2047
        the sum has 3 more bits (the last one sticky) , cut , rounded up only on a carry with all 3 set
        a carry out of exponent 255 : 0
        ze and c of the same sign (the magnitudes subtract) , er = the larger e + bits(difference) - 15 :
        er < 0 : 2047 if positive , 0 if negative

    range K : d = |quad center - register center| , i = d >> 5 , K = k[i] + ((k[i+1] - k[i]) (d & 31) + 16 >> 5)
              k[0] is 256 , from d = 320 up it is the last register

    type 0     : F = 0 (fog off)
    type 1 2 3 : F = f >> 3
    type 4 5   : F = 255 - E(x)              type 6 7 : F = E(x)
      x = f for 4 , 2047 - f for 6 ; 5 and 7 square it : x = (x (x + (x >> 10))) >> 11
      E(x) = T[x & 255] >> (x >> 8)

    color = (c (256 - F9) + fog F9 + 128) >> 8 , F9 = F + (F >> 7)

T, the 8 bit exponential:

    255 254 254 253 252 252 251 250 250 249 248 248 247 246 246 245
    244 244 243 242 242 241 240 240 239 238 238 237 236 236 235 234
    234 233 233 232 231 231 230 229 229 228 228 227 226 226 225 225
    224 223 223 222 222 221 220 220 219 219 218 217 217 216 216 215
    214 214 213 213 212 212 211 210 210 209 209 208 208 207 206 206
    205 205 204 204 203 203 202 201 201 200 200 199 199 198 198 197
    197 196 196 195 195 194 193 193 192 192 191 191 190 190 189 189
    188 188 187 187 186 186 185 185 184 184 183 183 182 182 181 181
    180 180 179 179 178 178 177 177 176 176 175 175 175 174 174 173
    173 172 172 171 171 170 170 169 169 169 168 168 167 167 166 166
    165 165 164 164 164 163 163 162 162 161 161 160 160 160 159 159
    158 158 157 157 157 156 156 155 155 155 154 154 153 153 152 152
    152 151 151 150 150 150 149 149 148 148 148 147 147 146 146 146
    145 145 144 144 144 143 143 142 142 142 141 141 141 140 140 139
    139 139 138 138 138 137 137 136 136 136 135 135 135 134 134 134
    133 133 132 132 132 131 131 131 130 130 130 129 129 129 128 127

With a z texture the quad's z is the smallest of these over the covered pixels:

    replace : (texel + bias) & 0xFFFFFF      add : (texel + bias + floor of the plane at the center) & 0xFFFFFF

## Blend, dither

    f9 = f + (f >> 7)                        f : 0 , 255 , or an 8 bit color or alpha (or 255 - it)
    out = min(255 , (s fs9 + d fd9) >> 8)    one sum , cut
    rgba6 dither : (v + m - (v >> 6)) >> 2   m = 0 2 / 3 1 by x , y

BP 0x41 bit 11, the subtract bit in public lists, does nothing.

## EFB copies

    filter r g b : ((p (c0 + c1) + t (c2 + c3 + c4) + n (c5 + c6)) >> 6) & 511 , then at most 255
    gamma        : round(255 (v / 255)^(1 / g)) , g = 1 , 1.7 , 2.2 , 2.2
    y = (66 r + 129 g + 25 b + 4224) >> 8
    u = (112 b - 38 r - 74 g + 32896) >> 8
    v = (112 r - 94 g - 18 b + 32896) >> 8
    xfb u v      : (left + 2 even + odd) >> 2       the first pair's left is its even pixel
    texture box  : (a + b + c + d) >> 2             on the stored bytes
    xfb y scale  : line i at t = i s : a + ((b - a) (t & 255) + 128 >> 8) , a b = grid lines t >> 8 and the next
                   while t <= (h - 1) 256
    field mode   : 0 every line i , 1 none , 2 i even , 3 i odd , written one stride apart
    clear        : x' = x & ~1 .. x' + ((w - 1) | 3) , held to the EFB
                   even h : lines y .. y + h - 1
                   odd h  : 16 line tiles from y , all full but the last ; the last has t lines , n = (t + 1) / 2
                            quad rows , pair p = (px - x') >> 1 ; bottom clamp (BP 0x52 bit 1) set : quad rows
                            0 .. n - 3 full , n - 2 and n - 1 only pairs with p + n + 1 even ; clamp off : quad rows
                            0 .. n - 2 full , n - 1 only pairs with p + n even . quad row n - 1's second line is
                            the line below the rect . z the same

    odd x        : read from x & ~1
    grid         : texture  nbx bw x nby bh (x 2 with the box filter) , xfb  (w + 15) & ~15 x h
    grid pixel   : texture  r g b a after filter and gamma , y u v a for I formats without bit 3
                   xfb      even (y , u' , v' , a) , odd (y , 0 , 0 , a)
    ring R[2][16][16] , never cleared :
      for g = 0 .. (gw + 15) / 16 - 1 , for ty = 0 .. (gh + 15) / 16 - 1 : n = g nty + ty , tile (g , ty) :
        pixel (x , y) inside the rect , and x != min(w , 16) - 1 when x is odd : R[n & 1][y & 15][x & 15] = it
        else : it = R[n & 1][y & 15][x & 15]
    then the box filter on the grid , the format's bits ; xfb bytes y0 u y1 v = E.y E.u' O.y E.v' , then the y scale

## EFB formats

BP 0x43 bits 0-2 pick the pixel format, bits 3-5 the z format. Format 0 (RGB8_Z24) and 1 (RGBA6_Z24) ignore the z format and keep 24 bit z. Format 2 (RGB565_Z16) has 3 samples a pixel, 16 bits each, for colour and for z:

    lines      : 264 (0 .. 263) , the 640 x 528 word space holds 640 x 264 x 3 samples
    word       : row 2 (y & ~1) + 2 ((x >> 5) & 1) + (x & 1) , column 64 (x >> 6) + 4 ((x & 31) >> 1) + 2 ((y ^ x >> 5) & 1)
                 and the next column ; even = s1[7:0] << 16 | s0 , odd = s2 << 8 | s1[15:8]
    color      : 565 , truncated ; read back by bit replication ; dither : 6 bit channels add bayer m = 0 2 / 3 1 ,
                 5 bit ones 2 m + ((x >> 1 ^ y >> 1) & 1) , then v + t - (v >> (8 - k)) , k the bits
    z format f : 0  z >> 8
                 1-3  (eb , emax , base) = (2 , 3 , 9) (3 , 7 , 10) (4 , 12 , 11) ; e = min(leading 1s of z , emax) ;
                      e << (16 - eb) | (z >> max(base - min(e , emax - 1) , 0)) & (2^(16 - eb) - 1)
                 4-7  ~(format f - 4) & 0xFFFF
                 the z test compares the stored values
    copy       : r g b = ((p1 c0 + p2 c1 + t0 c2 + t1 c3 + t2 c4 + n0 c5 + n1 c6) >> 6) & 511 , at most 255 , no rounding ;
                 p n t the lines above , below and this one , digits the samples ; alpha 255
    clear      : on line pairs from y & ~1 . both lines of a pair get what the even line's old samples give : the
                 colour , and each sample's z where the z test passes , z in the z format
    multisample: BP 0x00 bit 9 . sample k of pixel (x , y) is byte k of BP 1 + (x & 1) + 2 (y & 1) , x in bits 0-3 ,
                 y in bits 4-7 , 1/12 px ; an odd coordinate takes v , an even one 12 - v . a sample is covered when
                 it is inside the triangle (top-left rule) and the triangle visits the pixel : some point of the 1/12
                 grid from lo to 11 is inside , lo 0 for an odd coordinate , 1 for an even one . the colour is the
                 pixel center's
    peek       : a peek in format 2 hangs the Wii

All formats:

    z copy     : format 3 (Z24) reads the z words as r = z[23:16] , g = z[15:8] , b = z[7:0] , a = 255 , then the
                 color path : filter , clamps , gamma , the box per byte , bits 4-6 the format ; bit 3 does nothing and
                 there is no y u v (codes 1 3 9 10 12 store I8 , IA8 , I8 , IA4 , RGB565 of those bytes)
    z clear    : only with the z test and update bits set and where the clear z passes the test ; z off writes no z

How it was measured: Wii round 4 (z16 and aa), frames fitted on one set and checked on held-out frames and on a verifier's own frames. With this build, held-out z16 frames: 0 wrong bytes in the bytes the rule covers (before, 64,662 to 1,307,768 a frame). The only differences left are z peeks (the PE item above) and the line above line 0. The AA held-out frames: 0 wrong of 1,146,880, 92,800 and 337,920 bytes on the rule rows (before 21,402, 48,768 and 337,920). The verifier frames: 0 wrong of 2,017,280, 1,056,768 and 1,456,384 (z16), and 0 of 999,040, 798,336 and 337,920 (aa). Colour taps from samples that differ were in the verifier set.

Not measured, a choice in nullGC: the z of each sample of a multisampled pixel (the pixel center's), lines 264 and up (not drawn, copies clamp to 263), the line above line 0 without the top clamp (the nearest). A format 2 peek returns sample 0, a poke writes all 3 samples.

## Open

- An emboss whose source slot shows an emboss, and 8 texgens with a regular one in slot 7 moved by an emboss (every other vertex of the draw is wrong, by vertex order, not pixel x).
- Infinities and NaN. Denormals, w = 0 at a vertex, q = 0 at a vertex and a q plane of 0 along a column match nullGC.
- What the units do past the widths they need; p and q of slivers that need more than 26 bits (coverage matches, the texture coordinate does not, not modelled).
- What bilinear reads past a texture's size (non power of 2 repeat / mirror: a deterministic residue that looks like texture cache aliasing); mip levels 11 and up.
- The first draw after an indirect map moves can read the previous map's texel on the Wii (a cache or timing effect). The arithmetic of exponents up to 63 and the final wrap match.
- Line and point offsets with range bias or cylindrical wrap; light denominators that are denormal or exactly 0.
- The scissor limit's x side.
- y scale above 256, copies from an odd y, odd heights with a vertical filter (a stale line buffer), texture copies from an odd x (partly), the ring's contents at power on.
- In EFB format 2: the line above line 0 for a vertical filter without the top clamp, lines 264 and up, the z of the samples of a multisampled edge pixel, the colour of edge pixels on a gradient, sample positions outside 1/12 .. 11/12, and the sample pattern with multisampling off. A peek in format 2 hangs the Wii. See EFB formats.
- The z peek format (PE 0x08 bit 2). That belongs to the PE section, not to the EFB formats.
- A bump source in TEV stage 0 puts quads in other places on the Wii. nullGC does not.
