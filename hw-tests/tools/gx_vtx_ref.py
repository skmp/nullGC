#!/usr/bin/env python3
# reference model for the gx vertex loader (src/gc/gx/vtx/) , written independently of it :
# random vertex formats (vcd lo/hi , vat a/b/c , matrix index defaults , array base/stride) and random
# stream bytes , decoded here from the public vcd/vat field descriptions (yagcd) , one crc32 per case over
# the canonical vertices ; tests/gx_vtx_test.cpp makes the same cases (same xorshift32 sequence) , runs
# vtx_load and compares
#   gx_vtx_ref.py           print tests/gx_vtx_ref.h
#   gx_vtx_ref.py --write   write it
#   gx_vtx_ref.py --check   the committed tests/gx_vtx_ref.h must match (ctest)
#
# case k , every value one xorshift32 step (r) in this order :
#   vcd lo = r & 0x1FFFF , vcd hi = r & 0xFFFF , vat a , b , c = r , r , r , matidx a , b = r , r
#   arrays 0-11 : t = r ; base = RAM - (r & 0x3FFF) if t & 7 == 0 else 0x100000 + (r & 0xFFFFF) ; stride = r & 0xFF
#   n (vertices) = 1 + (r & 3) , then n * size stream bytes , r & 0xFF each ; the vat used is k & 7
# guest ram [0x100000 , RAM) holds byte(pa) = (pa * 0x9E3779B1) >> 24 (mod 2^32)
# canonical vertex (little endian) : pos[3] nrm[3] bin[3] tan[3] tex[8][2] as f32 bits ,
#   clr[2][4] bytes , pnmtx , texmtx[8] ; a case's crc covers its vertex size (u32) then its vertices
import os
import struct
import sys
import zlib

SEED = 0x2545F491
CASES = 2048
RAM = 24 * 1024 * 1024
PA_MASK = 0x03FFFFFF


class Rng:
    def __init__(self, s):
        self.s = s

    def __call__(self):
        s = self.s
        s ^= (s << 13) & 0xFFFFFFFF
        s ^= s >> 17
        s ^= (s << 5) & 0xFFFFFFFF
        self.s = s
        return s


def ram_byte(pa):
    if pa < 0x100000 or pa >= RAM:
        return 0
    return ((pa * 0x9E3779B1) & 0xFFFFFFFF) >> 24


def bits(v, lo, n):
    return (v >> lo) & ((1 << n) - 1)


# texcoord i : (word , cnt bit , fmt bit , shift bit) of the vat , from the vat a/b/c layout
TEX_FIELDS = [
    ((0, 21), (0, 22), (0, 25)),
    ((1, 0), (1, 1), (1, 4)),
    ((1, 9), (1, 10), (1, 13)),
    ((1, 18), (1, 19), (1, 22)),
    ((1, 27), (1, 28), (2, 0)),
    ((2, 5), (2, 6), (2, 9)),
    ((2, 14), (2, 15), (2, 18)),
    ((2, 23), (2, 24), (2, 27)),
]

COMP = {0: 1, 1: 1, 2: 2, 3: 2}  # anything else : 4 (f32 , undefined 5-7 too)
CLR = {0: 2, 1: 3, 2: 4, 3: 2, 4: 3}  # 5 (8888) and undefined : 4


def comp_size(f):
    return COMP.get(f, 4)


def clr_size(f):
    return CLR.get(f, 4)


class Src:
    # a byte source : the stream or an array read
    def __init__(self, data):
        self.d = data
        self.i = 0

    def take(self, n):
        b = self.d[self.i:self.i + n]
        self.i += n
        return b


def f32_bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def comps(src, fmt, cnt, frac):
    out = []
    for _ in range(cnt):
        b = src.take(comp_size(fmt))
        if fmt == 0:
            out.append(f32_bits(b[0] / (1 << frac)))
        elif fmt == 1:
            out.append(f32_bits(struct.unpack(">b", b)[0] / (1 << frac)))
        elif fmt == 2:
            out.append(f32_bits(struct.unpack(">H", b)[0] / (1 << frac)))
        elif fmt == 3:
            out.append(f32_bits(struct.unpack(">h", b)[0] / (1 << frac)))
        else:
            out.append(struct.unpack(">I", b)[0])
    return out


def widen(x, n):
    # n bit -> 8 bit : the bit pattern repeated , the top 8 bits of that
    return int((format(x, "0%db" % n) * 8)[:8], 2)


def color(src, fmt):
    b = src.take(clr_size(fmt))
    if fmt == 0:
        x = (b[0] << 8) | b[1]
        return [widen(x >> 11, 5), widen((x >> 5) & 63, 6), widen(x & 31, 5), 255]
    if fmt in (1, 2):
        return [b[0], b[1], b[2], 255]
    if fmt == 3:
        return [widen(b[0] >> 4, 4), widen(b[0] & 15, 4), widen(b[1] >> 4, 4), widen(b[1] & 15, 4)]
    if fmt == 4:
        x = (b[0] << 16) | (b[1] << 8) | b[2]
        return [widen(bits(x, 18, 6), 6), widen(bits(x, 12, 6), 6), widen(bits(x, 6, 6), 6), widen(bits(x, 0, 6), 6)]
    return [b[0], b[1], b[2], b[3]]


class Case:
    pass


def make_case(rng, k):
    c = Case()
    c.lo = rng() & 0x1FFFF
    c.hi = rng() & 0xFFFF
    c.vat = [rng(), rng(), rng()]
    c.mtx = [rng(), rng()]
    c.base = []
    c.stride = []
    for _ in range(12):
        t = rng()
        if t & 7 == 0:
            c.base.append(RAM - (rng() & 0x3FFF))
        else:
            c.base.append(0x100000 + (rng() & 0xFFFFF))
        c.stride.append(rng() & 0xFF)
    c.n = 1 + (rng() & 3)
    c.size = vtx_size(c)
    c.stream = bytes(rng() & 0xFF for _ in range(c.n * c.size))
    return c


def mode(c, attr):
    # attr : 'pos' 'nrm' 'c0' 'c1' or texcoord 0-7
    if attr == "pos":
        return bits(c.lo, 9, 2)
    if attr == "nrm":
        return bits(c.lo, 11, 2)
    if attr == "c0":
        return bits(c.lo, 13, 2)
    if attr == "c1":
        return bits(c.lo, 15, 2)
    return bits(c.hi, 2 * attr, 2)


def tex_field(c, i, f):
    w, b = TEX_FIELDS[i][f]
    return bits(c.vat[w], b, 5 if f == 2 else (1 if f == 0 else 3))


def vtx_size(c):
    a = c.vat[0]
    sz = bin(bits(c.lo, 0, 9)).count("1")
    ix = {0: 0, 1: 0, 2: 1, 3: 2}
    m = mode(c, "pos")
    sz += (3 if bits(a, 0, 1) else 2) * comp_size(bits(a, 1, 3)) if m == 1 else ix[m]
    m = mode(c, "nrm")
    nbt = bits(a, 9, 1)
    if m == 1:
        sz += (9 if nbt else 3) * comp_size(bits(a, 10, 3))
    else:
        sz += ix[m] * (3 if nbt and bits(a, 31, 1) else 1)
    for ch in (0, 1):
        m = mode(c, "c%d" % ch)
        sz += clr_size(bits(a, 14 + 4 * ch, 3)) if m == 1 else ix[m]
    for i in range(8):
        m = mode(c, i)
        sz += (2 if tex_field(c, i, 0) else 1) * comp_size(tex_field(c, i, 1)) if m == 1 else ix[m]
    return sz


def array_src(c, arr, idx, ofs, n):
    pa = (c.base[arr] + idx * c.stride[arr] + ofs) & PA_MASK
    if pa + n > RAM:
        return Src(bytes(n))
    return Src(bytes(ram_byte(pa + i) for i in range(n)))


def decode(c, s):
    a = c.vat[0]
    deq = bits(a, 30, 1)
    v = {}
    v["pnmtx"] = bits(c.mtx[0], 0, 6)
    v["texmtx"] = [bits(c.mtx[0], 6 + 6 * i, 6) for i in range(4)] + [bits(c.mtx[1], 6 * i, 6) for i in range(4)]
    v["pos"] = [0] * 3
    v["nrm"] = [0] * 3
    v["bin"] = [0] * 3
    v["tan"] = [0] * 3
    v["tex"] = [[0, 0] for _ in range(8)]
    v["clr"] = [[0] * 4, [0] * 4]
    if bits(c.lo, 0, 1):
        v["pnmtx"] = s.take(1)[0] & 63
    for i in range(8):
        if bits(c.lo, 1 + i, 1):
            v["texmtx"][i] = s.take(1)[0] & 63

    def index(m):
        b = s.take(1 if m == 2 else 2)
        return b[0] if m == 2 else (b[0] << 8) | b[1]

    def frac_pt(fmt, shift):
        if fmt >= 4 or (fmt <= 1 and not deq):
            return 0
        return shift

    m = mode(c, "pos")
    if m:
        fmt = bits(a, 1, 3)
        cnt = 3 if bits(a, 0, 1) else 2
        src = s if m == 1 else array_src(c, 0, index(m), 0, cnt * comp_size(fmt))
        p = comps(src, fmt, cnt, frac_pt(fmt, bits(a, 4, 5)))
        v["pos"] = p + [0] * (3 - cnt)
    m = mode(c, "nrm")
    if m:
        fmt = bits(a, 10, 3)
        cs = comp_size(fmt)
        # s8 6 / s16 14 fraction bits , u8 / u16 unscaled (measured on a wii , r3 cp)
        frac = {1: 6, 3: 14}.get(fmt, 0)
        nbt = bits(a, 9, 1)
        if m != 1 and nbt and bits(a, 31, 1):
            ixs = [index(m) for _ in range(3)]
            vec = [comps(array_src(c, 1, ixs[j], j * 3 * cs, 3 * cs), fmt, 3, frac) for j in range(3)]
        else:
            cnt = 9 if nbt else 3
            src = s if m == 1 else array_src(c, 1, index(m), 0, cnt * cs)
            q = comps(src, fmt, cnt, frac)
            vec = [q[0:3], q[3:6] if nbt else [0] * 3, q[6:9] if nbt else [0] * 3]
        v["nrm"], v["bin"], v["tan"] = vec
    for ch in (0, 1):
        m = mode(c, "c%d" % ch)
        if m:
            fmt = bits(a, 14 + 4 * ch, 3)
            src = s if m == 1 else array_src(c, 2 + ch, index(m), 0, clr_size(fmt))
            v["clr"][ch] = color(src, fmt)
    for i in range(8):
        m = mode(c, i)
        if m:
            fmt = tex_field(c, i, 1)
            cnt = 2 if tex_field(c, i, 0) else 1
            src = s if m == 1 else array_src(c, 4 + i, index(m), 0, cnt * comp_size(fmt))
            t = comps(src, fmt, cnt, frac_pt(fmt, tex_field(c, i, 2)))
            v["tex"][i] = t + [0] * (2 - cnt)
    return v


def canon(v):
    w = v["pos"] + v["nrm"] + v["bin"] + v["tan"] + [x for t in v["tex"] for x in t]
    b = struct.pack("<%dI" % len(w), *w)
    b += bytes(v["clr"][0] + v["clr"][1] + [v["pnmtx"]] + v["texmtx"])
    return b


def crcs():
    rng = Rng(SEED)
    out = []
    for k in range(CASES):
        c = make_case(rng, k)
        s = Src(c.stream)
        b = struct.pack("<I", c.size)
        for _ in range(c.n):
            b += canon(decode(c, s))
        assert s.i == len(c.stream)
        out.append(zlib.crc32(b))
    return out


def header():
    c = crcs()
    l = ["//generated by hw-tests/tools/gx_vtx_ref.py , do not edit (--write regenerates , ctest --check)",
         "#define GX_VTX_REF_SEED 0x%08X" % SEED,
         "#define GX_VTX_REF_CASES %d" % CASES,
         "static const u32 gx_vtx_ref_crc[GX_VTX_REF_CASES] = {"]
    # 8 a line , no comma after the last (clang-format keeps the rows then)
    for i in range(0, len(c), 8):
        l.append("\t" + ", ".join("0x%08X" % x for x in c[i:i + 8]) + ("," if i + 8 < len(c) else ""))
    l.append("};")
    return "\n".join(l) + "\n"


def main():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests", "gx_vtx_ref.h")
    h = header()
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        with open(path) as f:
            if f.read() != h:
                print("tests/gx_vtx_ref.h is stale , run hw-tests/tools/gx_vtx_ref.py --write")
                return 1
        print("ok")
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--write":
        with open(path, "w") as f:
            f.write(h)
        return 0
    sys.stdout.write(h)
    return 0


if __name__ == "__main__":
    sys.exit(main())
