#fp probes : any op over input records on the wii , nullgc or both (fpk.S)
import os
import random
import struct
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CODE, IN, OUT = 0x80100000, 0x80200000, 0x80A00000
CHUNK = 60000

A, B, C = 2, 3, 4


def x63(xo, a=0, b=0, c=0, rc=0):
	return 63 << 26 | 1 << 21 | a << 16 | b << 11 | c << 6 | xo << 1 | rc


def x59(xo, a=0, b=0, c=0, rc=0):
	return x63(xo, a, b, c, rc) & 0x03FFFFFF | 59 << 26


def x4(xo, a=0, b=0, c=0, rc=0):
	return x63(xo, a, b, c, rc) & 0x03FFFFFF | 4 << 26


OPS = {}
for p, f in (("f%s", x63), ("f%ss", x59), ("ps_%s", x4)):
	for n, xo, u in (("div", 18, "ab"), ("sub", 20, "ab"), ("add", 21, "ab"), ("mul", 25, "ac"), ("msub", 28, "abc"),
		("madd", 29, "abc"), ("nmsub", 30, "abc"), ("nmadd", 31, "abc")):
		OPS[p % n] = (f(xo, A, B if "b" in u else 0, C if "c" in u else 0), u)
OPS["fres"] = (x59(24, 0, B), "b")
OPS["frsqrte"] = (x63(26, 0, B), "b")
OPS["fsel"] = (x63(23, A, B, C), "abc")
OPS["frsp"] = (x63(12, 0, B), "b")
OPS["fctiw"] = (x63(14, 0, B), "b")
OPS["fctiwz"] = (x63(15, 0, B), "b")
OPS["fmr"] = (x63(72, 0, B), "b")
OPS["ps_res"] = (x4(24, 0, B), "b")
OPS["ps_rsqrte"] = (x4(26, 0, B), "b")
OPS["ps_sel"] = (x4(23, A, B, C), "abc")
OPS["ps_sum0"] = (x4(10, A, B, C), "abc")
OPS["ps_sum1"] = (x4(11, A, B, C), "abc")
OPS["ps_muls0"] = (x4(12, A, 0, C), "ac")
OPS["ps_muls1"] = (x4(13, A, 0, C), "ac")
OPS["ps_madds0"] = (x4(14, A, B, C), "abc")
OPS["ps_madds1"] = (x4(15, A, B, C), "abc")
OPS["ps_merge00"] = (x4(528, A, B), "ab")
OPS["ps_merge01"] = (x4(560, A, B), "ab")
OPS["ps_merge10"] = (x4(592, A, B), "ab")
OPS["ps_merge11"] = (x4(624, A, B), "ab")
OPS["ps_mr"] = (x4(72, 0, B), "b")
OPS["ps_neg"] = (x4(40, 0, B), "b")
OPS["ps_abs"] = (x4(264, 0, B), "b")
OPS["fcmpu"] = (63 << 26 | A << 16 | B << 11, "ab")


def kernel():
	with tempfile.TemporaryDirectory() as t:
		subprocess.check_call([os.environ.get("NGC_PPC_GCC", "powerpc64-linux-gnu-gcc"), "-m32", "-mcpu=750", "-mbig-endian",
			"-nostdlib", "-Wa,-mregnames", "-c", "-o", t + "/k.o", HERE + "/fpk.S"])
		subprocess.check_call(["powerpc64-linux-gnu-objcopy", "-O", "binary", "-j", ".text", t + "/k.o", t + "/k.bin"])
		return open(t + "/k.bin", "rb").read()


K = kernel()


#recs : [(a0 , a1 , b0 , b1 , c0 , c1)] as u64 -> [(d0 , d1 , fpscr , cr)]
def run(t, op, recs, fpscr=0):
	w = OPS[op][0] if isinstance(op, str) else op
	o = struct.unpack(">I", K[4:8])[0]
	t.write(CODE, K[:o] + struct.pack(">I", w) + K[o + 4:])
	out = []
	for i in range(0, len(recs), CHUNK):
		r = recs[i:i + CHUNK]
		t.write(IN, b"".join(struct.pack(">6Q", *x) for x in r))
		s = t.call(CODE, (IN, OUT, len(r), fpscr), secs=20)
		if s[0]:
			raise RuntimeError("%s : vector %X at %08X" % (op, s[0], s[2]))
		d = t.read(OUT, len(r) * 24)
		out += [x for x in struct.iter_unpack(">QQII", d)]
	return out


def d2u(v):
	return struct.unpack(">Q", struct.pack(">d", v))[0]


def u2d(v):
	return struct.unpack(">d", struct.pack(">Q", v))[0]


#a single's bits as the double the fpr holds
def s2u(v):
	return d2u(struct.unpack(">f", struct.pack(">I", v))[0]) if (v >> 23 & 255) != 255 or not v & 0x7FFFFF else \
		(v >> 31) << 63 | 0x7FF << 52 | (v & 0x7FFFFF) << 29


SPECIAL_D = [0, 1, 0xFFFFFFFFFFFFF, 1 << 52, 0x3FF << 52, 0x7FE << 52 | (1 << 52) - 1, 0x7FF << 52, 0x7FF8 << 48, 0x7FF0000000000001,
	0x7FF7FFFFFFFFFFFF, 0x7FFFFFFFFFFFFFFF, 0x4000 << 48, 0x3FE0 << 48]
SPECIAL_S = [0, 1, 0x7FFFFF, 0x800000, 0x3F800000, 0x7F7FFFFF, 0x7F800000, 0x7FC00000, 0x7F800001, 0x7FBFFFFF, 0x40000000, 0x3F800001,
	0x3FFFFFFF]


#singles w/ exponents near each other , full doubles , edges
def vectors(n, seed=1, kind="s"):
	r = random.Random(seed)

	def one():
		k = r.random()
		g = r.getrandbits(1)
		if k < .08:
			v = r.choice(SPECIAL_S) if kind == "s" else r.choice(SPECIAL_D)
			return s2u(g << 31 | v) if kind == "s" else g << 63 | v
		if k < .16:
			return s2u(r.getrandbits(32)) if kind == "s" else r.getrandbits(64)
		e = r.randint(-14, 14)
		m = r.getrandbits(52) if r.random() < .7 else (1 << 52) - 1 - r.getrandbits(r.randint(1, 30)) if r.random() < .5 \
			else r.getrandbits(r.randint(1, 30))
		if kind == "s":
			return s2u(g << 31 | (127 + e) << 23 | m >> 29 if r.random() < .7 else g << 31 | (127 + e) << 23 | m & 0x7FFFFF)
		return g << 63 | (1023 + e) << 52 | m
	return [tuple(one() for _ in range(6)) for _ in range(n)]
