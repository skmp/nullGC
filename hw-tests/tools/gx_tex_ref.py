#!/usr/bin/env python3
# reference texture decoder for tests/gx_tex_test.cpp , independent of nullGC's tex/ code :
# written per texel (block address + offset of each (x , y)) from the public gx texture format descriptions ,
# where the c++ decodes whole blocks out of be words
# the test fills guest ram w/ bytes from a xorshift32 stream , loads a palette w/ a tlut load , decodes ,
# and compares the crc32 (zlib) of the r g b a output against the table this prints
#   gx_tex_ref.py           print the table
#   gx_tex_ref.py --check   the table must be the one in tests/gx_tex_test.cpp (ctest)
#   gx_tex_ref.py --dump n  print case n's texels
import os
import re
import sys
import zlib

I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, CI4, CI8, CI14X2, CMPR = 0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 14
TL_IA8, TL_RGB565, TL_RGB5A3 = 0, 1, 2

# block width , height , bytes
GEOM = {
    I4: (8, 8, 32), CI4: (8, 8, 32), CMPR: (8, 8, 32),
    I8: (8, 4, 32), IA4: (8, 4, 32), CI8: (8, 4, 32),
    IA8: (4, 4, 32), RGB565: (4, 4, 32), RGB5A3: (4, 4, 32), CI14X2: (4, 4, 32),
    RGBA8: (4, 4, 64),
}

# the cases : format , width , height , tlut format
CASES = [
    (I4, 8, 8, 0), (I4, 16, 16, 0), (I4, 13, 7, 0),
    (I8, 8, 4, 0), (I8, 24, 12, 0), (I8, 5, 3, 0),
    (IA4, 16, 8, 0), (IA4, 11, 9, 0),
    (IA8, 8, 8, 0), (IA8, 7, 5, 0),
    (RGB565, 16, 16, 0), (RGB565, 6, 10, 0),
    (RGB5A3, 16, 16, 0), (RGB5A3, 9, 9, 0),
    (RGBA8, 8, 8, 0), (RGBA8, 10, 6, 0),
    (CI4, 16, 16, TL_IA8), (CI4, 16, 16, TL_RGB565), (CI4, 9, 11, TL_RGB5A3),
    (CI8, 16, 8, TL_IA8), (CI8, 16, 8, TL_RGB565), (CI8, 12, 5, TL_RGB5A3),
    (CI14X2, 8, 8, TL_IA8), (CI14X2, 8, 8, TL_RGB565), (CI14X2, 6, 7, TL_RGB5A3),
    (CMPR, 8, 8, 0), (CMPR, 16, 16, 0), (CMPR, 12, 20, 0), (CMPR, 32, 8, 0),
]


def entries(fmt):
    return {CI4: 16, CI8: 256, CI14X2: 16384}.get(fmt, 0)


def xorshift(seed):
    x = seed
    while True:
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        yield x


def stream(seed, n):
    g = xorshift(seed)
    return bytes(next(g) & 0xFF for _ in range(n))


def size(fmt, w, h):
    bw, bh, bs = GEOM[fmt]
    return ((w + bw - 1) // bw) * ((h + bh - 1) // bh) * bs


# bit replication
def ext(v, bits):
    r, n = 0, 0
    while n < 8:
        r = (r << bits) | v
        n += bits
    return r >> (n - 8)


def rgb565(v):
    return (ext(v >> 11, 5), ext((v >> 5) & 63, 6), ext(v & 31, 5), 255)


def rgb5a3(v):
    if v & 0x8000:
        return (ext((v >> 10) & 31, 5), ext((v >> 5) & 31, 5), ext(v & 31, 5), 255)
    return (ext((v >> 8) & 15, 4), ext((v >> 4) & 15, 4), ext(v & 15, 4), ext((v >> 12) & 7, 3))


def ia8(v):
    i = v & 255
    return (i, i, i, v >> 8)


def be16(b, o):
    return (b[o] << 8) | b[o + 1]


# the palette is loaded at tlut line r (TLUT_OFS in the c++) : entry e in line (r * 16 + e) & 0x3FFF , a lookup reads
# line (r << 4 | idx) & 0x3FFF (or-ed , measured on a wii , docs/hw/GX_PIXEL.md)
TLUT_R = 0x40


def palette(tlut, tf, idx):
    e = ((((TLUT_R << 4) | idx) & 0x3FFF) - TLUT_R * 16) & 0x3FFF
    v = be16(tlut, e * 2)
    return (ia8, rgb565, rgb5a3)[tf](v)


def cmpr_texel(d, sb, x, y):
    c0, c1 = be16(d, sb), be16(d, sb + 2)
    a, b = rgb565(c0), rgb565(c1)
    sel = (d[sb + 4 + y] >> (6 - 2 * x)) & 3
    if sel == 0:
        return a
    if sel == 1:
        return b
    # console reported mixes (3/8 5/8) , 3 color mode : index 3 = the average w/ alpha 0
    if c0 > c1:
        if sel == 2:
            return tuple((5 * a[i] + 3 * b[i]) >> 3 for i in range(3)) + (255,)
        return tuple((3 * a[i] + 5 * b[i]) >> 3 for i in range(3)) + (255,)
    avg = tuple((a[i] + b[i]) // 2 for i in range(3))
    return avg + ((255,) if sel == 2 else (0,))


def texel(d, fmt, w, x, y, tlut, tf):
    bw, bh, bs = GEOM[fmt]
    base = ((y // bh) * ((w + bw - 1) // bw) + x // bw) * bs
    bx, by = x % bw, y % bh
    n = by * bw + bx
    if fmt in (I4, CI4):
        v = d[base + n // 2]
        v = v >> 4 if n % 2 == 0 else v & 15
        if fmt == CI4:
            return palette(tlut, tf, v)
        v = ext(v, 4)
        return (v, v, v, v)
    if fmt in (I8, CI8):
        v = d[base + n]
        if fmt == CI8:
            return palette(tlut, tf, v)
        return (v, v, v, v)
    if fmt == IA4:
        v = d[base + n]
        i = ext(v & 15, 4)
        return (i, i, i, ext(v >> 4, 4))
    if fmt == RGBA8:
        return (d[base + 2 * n + 1], d[base + 32 + 2 * n], d[base + 32 + 2 * n + 1], d[base + 2 * n])
    if fmt == CMPR:
        sb = base + ((by // 4) * 2 + bx // 4) * 8
        return cmpr_texel(d, sb, bx % 4, by % 4)
    v = be16(d, base + 2 * n)
    if fmt == IA8:
        return ia8(v)
    if fmt == RGB565:
        return rgb565(v)
    if fmt == RGB5A3:
        return rgb5a3(v)
    return palette(tlut, tf, v & 0x3FFF)


# case n : texture bytes seed 0x1234567 + n , palette bytes seed 0x7654321 + n (same as the c++)
def decode(n):
    fmt, w, h, tf = CASES[n]
    d = stream(0x1234567 + n, size(fmt, w, h))
    tlut = stream(0x7654321 + n, entries(fmt) * 2)
    out = bytearray()
    for y in range(h):
        for x in range(w):
            out += bytes(texel(d, fmt, w, x, y, tlut, tf))
    return bytes(out)


def table():
    return ["\t{ 0x%X, %d, %d, %d, 0x%08X }," % (c + (zlib.crc32(decode(i)),)) for i, c in enumerate(CASES)]


def main():
    t = table()
    if len(sys.argv) > 2 and sys.argv[1] == "--dump":
        n = int(sys.argv[2])
        fmt, w, h, tf = CASES[n]
        d = decode(n)
        for y in range(h):
            print(" ".join("%02x%02x%02x%02x" % tuple(d[(y * w + x) * 4:(y * w + x) * 4 + 4]) for x in range(w)))
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests", "gx_tex_test.cpp")
        got = []
        with open(src) as f:
            for l in f:
                if re.match(r"\t\{ 0x[0-9A-F]+, \d+, \d+, \d, 0x[0-9A-F]{8} \},", l):
                    got.append(l.rstrip("\n"))
        if got != t:
            print("tests/gx_tex_test.cpp's table differs from the model's :")
            print("\n".join(t))
            return 1
        print("ok")
        return 0
    print("\n".join(t))
    return 0


if __name__ == "__main__":
    sys.exit(main())
