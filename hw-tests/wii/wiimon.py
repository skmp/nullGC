#!/usr/bin/env python3
#host side of the wii monitor (mon.c)
#wiimon.py load x.dol | ping | update x.dol | run [--force] x.dol.. | quit , the address is $WII (or --wii ip)
import fcntl
import os
import socket
import struct
import sys
import time
import zlib

PORT = 4300
HBC_PORT = 4299
TB_HZ = 60750000
VEC = {0x200: "machine check", 0x300: "dsi", 0x400: "isi", 0x500: "external", 0x600: "alignment", 0x700: "program",
	0x800: "fp unavailable", 0x900: "timeout", 0xC00: "sc"}


#the homebrew channel's loader protocol : HAXX , version 0.5 , args size , packed size , size , data , args
def hbc_load(ip, data, name):
	z = zlib.compress(data, 9)
	a = name.encode() + b"\0"
	s = socket.create_connection((ip, HBC_PORT), 10)
	s.sendall(b"HAXX" + struct.pack(">BBHII", 0, 5, len(a), len(z), len(data)))
	s.sendall(z + a)
	s.close()


#one user of the console at a time : held until the process ends (or close)
LOCK = os.environ.get("WII_LOCK", "/tmp/wiimon.lock")


class Wii:
	def __init__(self, ip=None, timeout=45):
		self.lock = open(LOCK, "w")
		fcntl.flock(self.lock, fcntl.LOCK_EX)
		self.s = socket.create_connection((ip or os.environ["WII"], PORT), 10)
		self.s.settimeout(timeout)
		self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

	def close(self):
		self.s.close()
		self.lock.close()

	def get(self, n):
		b = bytearray()
		while len(b) < n:
			c = self.s.recv(min(n - len(b), 65536))
			if not c:
				raise EOFError("wii closed the connection")
			b += c
		return bytes(b)

	def write(self, addr, data):
		for o in range(0, len(data), 0x10000):
			c = data[o:o + 0x10000]
			self.s.sendall(struct.pack(">III", ord("w"), addr + o, len(c)) + c)
			if self.get(4) != b"\0\0\0W":
				raise IOError("bad write reply")

	def read(self, addr, n):
		self.s.sendall(struct.pack(">III", ord("r"), addr, n))
		return self.get(n)

	#-> (status , r3 , srr0 , srr1 , dar , dsisr , lr , r1 , ticks) , watchdog needs ee
	def call(self, addr, args=(), secs=10, msr=0x8000):
		a = (list(args) + [0] * 4)[:4]
		self.s.sendall(struct.pack(">8I", ord("x"), addr, *a, msr, int(min(secs, 35) * TB_HZ)))
		return struct.unpack(">9I", self.get(36))

	def quit(self):
		self.s.sendall(struct.pack(">I", ord("q")))

	#replaces the running monitor : the new image goes to staging , a copy loop takes the place of the loader's
	#return stub in the saved mem1 low (at save) , then quit (which closes the sockets) runs it
	def update(self, d, save=None):
		h = struct.unpack(">64I", d[:256])
		sec = [(h[18 + i], d[h[i]:h[i] + h[36 + i]]) for i in range(18) if h[36 + i]]
		lo = min(a for a, b in sec)
		img = bytearray(max(a + len(b) for a, b in sec) - lo)
		for a, b in sec:
			img[a - lo:a - lo + len(b)] = b
		img += bytes(-len(img) & 31)
		self.write(0x80800000, bytes(img))
		lis = lambda r, v: [0x3C000000 | r << 21 | v >> 16, 0x60000000 | r << 21 | r << 16 | v & 0xFFFF]
		#r3 src r4 dst r5 words r6 = word : copy , flush , jump
		c = lis(3, 0x80800000 - 4) + lis(4, lo - 4) + lis(5, len(img) // 4) + [0x7CA903A6,
			0x84C30004, 0x94C40004, 0x7C00206C, 0x7C0004AC, 0x7C0027AC, 0x4200FFEC, 0x7C0004AC, 0x4C00012C]
		c += lis(4, h[56]) + [0x7C8903A6, 0x4E800420]
		if save is None:
			save = struct.unpack(">I", self.read(0x81200004, 4))[0]
		self.write(save + 0x1800, struct.pack(">%dI" % len(c), *c))
		self.quit()

	#-> entry
	def dol(self, d):
		h = struct.unpack(">64I", d[:256])
		for i in range(18):
			if h[36 + i]:
				self.write(h[18 + i], d[h[i]:h[i] + h[36 + i]])
		return h[56]


def why(r):
	return "ok" if not r[0] else "%s srr0 %08X srr1 %08X dar %08X dsisr %08X lr %08X" % ((VEC.get(r[0], hex(r[0])),) + r[2:7])


#the hw-tests that pass on a wii , the rest isn't run unless forced : gx_pe_irq hung one , gx_copy_tex sets pe format 3
#(2 is suspected of a lockup , see gx.py) and the phase 3 ones drive hardware that isn't a gamecube's there
SAFE = ("smoke_", "int_", "br_", "ext_", "ls_", "sys_", "fp_", "ps_")


def refused(paths):
	return [p for p in paths if not os.path.basename(p).startswith(SAFE)]


#one hw-test dol built w/ NGC_HW_WII -> (total , passed , failed , log)
def run_test(w, path, secs=20, msr=0x8000, force=False):
	if not force and refused([path]):
		raise ValueError("%s can hang the console" % path)
	w.write(0x80002000, bytes(0x340))
	e = w.dol(open(path, "rb").read())
	r = w.call(e, secs=secs, msr=msr)
	b = struct.unpack(">208I", w.read(0x80002000, 832))
	log = [b[8 + i * 3:11 + i * 3] for i in range(min(b[3], 64))]
	return r, b[0] == 0x4E474354, b[1], b[2], b[3], log


def main(a):
	ip = os.environ.get("WII")
	if a[:1] == ["--wii"]:
		ip = a[1]
		a = a[2:]
	if a[0] == "load":
		hbc_load(ip, open(a[1], "rb").read(), os.path.basename(a[1]))
		for i in range(40):
			try:
				Wii(ip)
				print("monitor up")
				return 0
			except OSError:
				time.sleep(1)
		print("no monitor after 40 s")
		return 1
	force = a[:2] == ["run", "--force"]
	if force:
		del a[1]
	bad = refused(a[1:]) if a[0] == "run" and not force else []
	if bad:
		print("not run , these can hang the console (it then needs a power cycle) : %s\nrun --force does it anyway" %
			" ".join(os.path.basename(p) for p in bad))
		return 2
	w = Wii(ip)
	if a[0] == "ping":
		print(w.read(0x80000000, 32).hex())
	elif a[0] == "update":
		w.update(open(a[1], "rb").read(), int(a[2], 16) if len(a) > 2 else None)
	elif a[0] == "quit":
		w.quit()
	elif a[0] == "run":
		for p in a[1:]:
			r, done, t, ok, bad, log = run_test(w, p, force=force)
			print("%-22s %s %d/%d %s" % (os.path.basename(p), "done" if done else "CUT", ok, t, why(r)))
			for i, g, e in log:
				print("    id %d got %08X want %08X" % (i, g, e))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
