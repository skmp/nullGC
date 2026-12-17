#gx probes : command streams + efb readback (gxk.c) , on the wii (wiimon.Wii) or nullgc (emu.Emu)
import os
import struct
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CODE, REQ, SRC, DST = 0x80100000, 0x80108000, 0x80600000, 0x80800000


def kernel():
	with tempfile.TemporaryDirectory() as t:
		cc = os.environ.get("NGC_PPC_GCC", "powerpc64-linux-gnu-gcc")
		subprocess.check_call([cc, "-m32", "-mcpu=750", "-mbig-endian", "-O2", "-Wall", "-ffreestanding", "-nostdlib", "-fno-pic",
			"-fno-builtin", "-fno-stack-protector", "-msoft-float", "-mno-sdata", "-static", "-no-pie", "-Wl,-Ttext=0x80100000",
			"-Wl,--build-id=none", "-Wl,-e,gxk", "-o", t + "/k.elf", HERE + "/gxk.c"])
		subprocess.check_call(["powerpc64-linux-gnu-objcopy", "-O", "binary", "-j", ".init", "-j", ".text", "-j", ".rodata", t + "/k.elf",
			t + "/k.bin"])
		return open(t + "/k.bin", "rb").read()


K = kernel()


class Stream:
	def __init__(self):
		self.b = bytearray()

	def u8(self, *v):
		self.b += bytes(v)

	def u16(self, *v):
		self.b += struct.pack(">%dH" % len(v), *v)

	def u32(self, *v):
		self.b += struct.pack(">%dI" % len(v), *v)

	def f32(self, *v):
		self.b += struct.pack(">%df" % len(v), *v)

	def bp(self, r, v):
		#a wii locked up (power cycle) after a scene w/ format 2 , no multisampling , and an efb peek ; 3 is untested
		if r == 0x43 and v & 7 in (2, 3):
			raise ValueError("pe format %d : may lock up the console" % (v & 7))
		self.b += struct.pack(">BI", 0x61, r << 24 | v & 0xFFFFFF)

	def cp(self, r, v):
		self.b += struct.pack(">BBI", 8, r, v)

	def xf(self, a, *v):
		self.b += struct.pack(">BI", 0x10, (len(v) - 1) << 16 | a)
		for x in v:
			self.b += struct.pack(">f", x) if isinstance(x, float) else struct.pack(">I", x)

	def draw(self, prim, vat, n):
		self.b += struct.pack(">BH", 0x80 | prim << 3 | vat, n)

	def finish(self):
		self.bp(0x45, 2)
		self.b += bytes(-len(self.b) & 31)
		self.b += bytes(32)


#hw : the top byte of a z peek is junk , mask it
#rects : (x , y , w , h , z) -> (done , cp_sr , dist , token , isr) , [rows of words]
def run(t, st, rects=(), flags=1):
	b = bytes(st.b) + bytes(-len(st.b) & 31)
	t.write(CODE, K)
	t.write(SRC, b)
	r, o = [], DST
	for x in rects:
		r += list(x) + [o]
		o += x[2] * x[3] * 4
	r += [0] * (48 - len(r))
	t.write(REQ, struct.pack(">4I", flags, SRC, len(b), len(rects)) + struct.pack(">48I", *r) + bytes(20))
	s = t.call(CODE, (REQ,), secs=15)
	if s[0]:
		raise RuntimeError("gx : vector %X at %08X" % (s[0], s[2]))
	q = struct.unpack(">5I", t.read(REQ + 16 + 192, 20))
	out = []
	if q[0] == 1:
		d = t.read(DST, o - DST)
		p = 0
		for x in rects:
			out.append([struct.unpack_from(">%dI" % x[2], d, p + y * x[2] * 4) for y in range(x[3])])
			p += x[2] * x[3] * 4
	return q, out


#the hw-tests' R_SETUP (tests/gx_raster.inc) : vertex xy are efb pixels , z + 2^24 is the 24 bit window z ,
#pos xyz f32 + clr0 rgba8 direct , one tev stage passes the color , z off , no blend
def setup(s):
	s.cp(0x50, 1 << 9 | 1 << 13)
	s.cp(0x60, 0)
	s.cp(0x70, 1 | 4 << 1 | 1 << 13 | 5 << 14)
	s.cp(0x30, 0)
	s.xf(0, 1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0.)
	for a, v in ((0x1018, 0), (0x1008, 1), (0x1009, 1), (0x100E, 1), (0x1010, 1), (0x1012, 0), (0x103F, 0)):
		s.xf(a, v)
	s.xf(0x101A, 1024., 1024., 16777216., 342., 342., 16777216.)
	s.xf(0x1020, 1 / 1024, 0., 1 / 1024, 0., 2. ** -24, 0., 1)
	#aa sample positions : they move the coverage w/ aa off too (hw) , never leave them to the last user
	for r in (1, 2, 3, 4):
		s.bp(r, 0x666666)
	s.bp(0, 1 << 4)
	s.bp(0x10, 0)
	s.bp(0x28, 0)
	s.bp(0xC0, 0x08FFFA)
	s.bp(0xC1, 0x08FFD0)
	for i in (0, 2, 4, 6):
		s.bp(0xF6 + i, 4)
		s.bp(0xF7 + i, 0xE)
	for r, v in ((0xF3, 0x3F0000), (0xF5, 0), (0x40, 0), (0x41, 0x18), (0x42, 0), (0x43, 0), (0x44, 3), (0x20, 342 | 342 << 12),
		(0x21, (342 + 527) | (342 + 639) << 12), (0x59, 171 | 171 << 10), (0x22, 0), (0xE8, 0), (0xF1, 0), (0x53, 21 << 12 | 22 << 18),
		(0x54, 21)):
		s.bp(r, v)


def tri(s, *v):
	s.draw(2, 0, len(v))
	for x, y, z, c in v:
		s.f32(x, y, z)
		s.u32(c)


def rect(s, x0, y0, x1, y1, z, c):
	s.draw(0, 0, 4)
	for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
		s.f32(x, y, z)
		s.u32(c)
