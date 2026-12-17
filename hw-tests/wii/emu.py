#nullgc behind the same interface as wiimon.Wii (write / read / call) : the probe's memory goes into a dol , the
#headless build runs it once and dumps ram
import os
import struct
import subprocess
import tempfile

BASE = 0x80000000
LO = 0x80003100
BOOT = 0x80003100
RET = 0x80003200


def li32(r, v):
	return [0x3C000000 | r << 21 | (v >> 16) & 0xFFFF, 0x60000000 | r << 21 | r << 16 | v & 0xFFFF]


class Emu:
	def __init__(self, exe=None, args=()):
		self.exe = exe or os.environ["NGC_EXE"]
		self.args = list(args)
		self.ram = bytearray(0x01800000)
		self.top = LO + 0x200

	def write(self, addr, data):
		a = addr & 0x3FFFFFFF
		self.ram[a:a + len(data)] = data
		self.top = max(self.top, BASE + a + len(data))

	def read(self, addr, n):
		a = addr & 0x3FFFFFFF
		return bytes(self.ram[a:a + n])

	#status 0 or "timeout" (0x900)
	def call(self, addr, args=(), secs=10, msr=0):
		a = (list(args) + [0] * 4)[:4]
		c = li32(3, 0x3032) + [0x7C600124, 0x4C00012C] + li32(3, 0xE0000000) + [0x7C78E3A6]
		c += li32(3, 0x0C008000) + [0x7C79E3A6, 0x4C00012C] + li32(1, 0x817F0000)
		for i in range(4):
			c += li32(3 + i, a[i])
		c += li32(0, addr) + [0x7C0903A6, 0x4E800421] + li32(4, RET) + [0x90640000, 0x38600001, 0x90640004, 0x48000000]
		self.write(RET, bytes(8))
		self.write(BOOT, struct.pack(">%dI" % len(c), *c))
		n = (self.top - LO + 31) & ~31
		h = [0] * 64
		h[0], h[18], h[36], h[56] = 0x100, LO, n, BOOT
		with tempfile.TemporaryDirectory() as t:
			d, m = t + "/p.dol", t + "/ram"
			open(d, "wb").write(struct.pack(">64I", *h) + self.ram[LO - BASE:LO - BASE + n])
			subprocess.run([self.exe, "--test", "--max-cycles", str(int(secs * 486e6)), "--dump-ram", m] + self.args + [d],
				stdout=subprocess.DEVNULL)
			self.ram = bytearray(open(m, "rb").read())
		r = struct.unpack(">2I", self.read(RET, 8))
		return (0 if r[1] else 0x900, r[0]) + (0,) * 7
