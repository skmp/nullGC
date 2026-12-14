#!/usr/bin/env python3
#iplfont tests : yay0 round trips , the committed blobs' layout , and (w/ the pinned pillow + fonts)
#the decoded blobs against fresh renders
#usage: test_iplfont.py [unittest args] , NGC_IPLFONT_CACHE as for iplfont.py
import os
import sys
import random
import struct
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import yay0
import iplfont

CACHE = os.environ.get("NGC_IPLFONT_CACHE", os.path.expanduser("~/.cache/nullgc-iplfont"))
HDR = ">10HIHHHHHHII4B"


def have_fonts():
	try:
		import PIL
	except ImportError:
		return False
	return iplfont.versions_ok() and all(os.path.exists(iplfont.font_path(CACHE, n)) for n in iplfont.FONTS)


class Yay0(unittest.TestCase):
	def rt(self, b):
		z = yay0.encode(b)
		self.assertEqual(z[:4], b"Yay0")
		self.assertEqual(len(z) % 4, 0)
		self.assertEqual(yay0.decode(z), b)
		return z

	def test_small(self):
		for b in (b"", b"a", b"ab", b"abc", b"aaaa", b"abcabc", bytes(18), bytes(19), bytes(273), bytes(274)):
			self.rt(b)

	def test_runs(self):
		#max length , max distance , overlapping copies
		r = random.Random(7)
		blk = bytes(r.randrange(256) for i in range(4096))
		self.rt(blk + blk + blk[:300])
		self.rt(bytes(r.randrange(256) for i in range(4097)) + blk[:3])
		z = self.rt(bytes(100000))
		self.assertLess(len(z), 2000)

	def test_random(self):
		r = random.Random(1)
		for n in (1000, 20000):
			self.rt(bytes(r.randrange(256) for i in range(n)))
			self.rt(bytes(r.choice(b"\0\0\0\x55\xAA\xFF") for i in range(n)))

	def test_decode_errors(self):
		with self.assertRaises(ValueError):
			yay0.decode(b"Yaz0" + bytes(12))
		#a link at the start
		with self.assertRaises(ValueError):
			yay0.decode(b"Yay0" + struct.pack(">III", 4, 20, 22) + bytes(4) + b"\x10\x00")


#glyph n of a decoded font : 24x24 2 bit levels
def cell(raw, n):
	img = struct.unpack(">I", raw[0x24:0x28])[0]
	s, r, c = n // 441, n % 441 // 21, n % 21
	g = []
	for y in range(24):
		Y = r * 24 + y
		row = []
		for x in range(24):
			X = c * 24 + x
			b = raw[img + s * 0x10000 + Y // 8 * 1024 + X // 8 * 16 + Y % 8 * 2 + X % 8 // 4]
			row.append(b >> (6 - 2 * (X % 4)) & 3)
		g.append(row)
	return g


#ink bounding box (x0 , y0 , x1 , y1) , None if blank
def bbox(g):
	pts = [(x, y) for y in range(24) for x in range(24) if g[y][x]]
	if not pts:
		return None
	return min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)


def peak(g):
	return max(max(r) for r in g)


class Blobs(unittest.TestCase):
	def check(self, path, room, ftype, glyphs, nsheets):
		z = open(path, "rb").read()
		self.assertLessEqual(len(z), room)
		raw = yay0.decode(z)
		h = struct.unpack(HDR, raw[:0x30])
		self.assertEqual(h[0], ftype)
		self.assertEqual(h[8:10], (24, 24))
		self.assertEqual(h[10:17], (0x20000, 0, 21, 21, 512, 512, 0x30))
		img = h[17]
		self.assertEqual(img, (0x30 + glyphs + 31) & ~31)
		self.assertEqual(h[18], nsheets * 0x20000)
		self.assertEqual(h[19:], (0x00, 0x55, 0xAA, 0xFF))
		#the sdk's buffer : header + width table + sheets fit , decoded size a 32 byte multiple
		self.assertEqual(len(raw), img + h[18] // 2)
		self.assertEqual(len(raw) % 32, 0)
		widths = raw[0x30:0x30 + glyphs]
		self.assertTrue(all(w <= 24 for w in widths))
		self.assertEqual(h[6], max(widths))
		self.assertEqual(raw[0x30 + glyphs:img], bytes(img - 0x30 - glyphs))
		return raw

	def test_ansi(self):
		raw = self.check(iplfont.OUT_ANSI, 0x3000, 0, 224, 1)
		#'A' has a width
		self.assertEqual(raw[0x30 + 0x21] > 0, True)

	def test_ansi_glyphs(self):
		raw = yay0.decode(open(iplfont.OUT_ANSI, "rb").read())
		#thin stems reach full intensity ('|' , broken bar)
		for c in (0x7C, 0xA6):
			self.assertEqual(peak(cell(raw, c - 0x20)), 3, hex(c))
		#soft hyphen drawn as a hyphen
		self.assertEqual(raw[0x30 + 0xAD - 0x20], raw[0x30 + 0x2D - 0x20])
		self.assertEqual(cell(raw, 0xAD - 0x20), cell(raw, 0x2D - 0x20))
		#glyphs moved right to fit ('_' , florin) don't overhang their width
		for c in (0x5F, 0x83):
			self.assertLess(bbox(cell(raw, c - 0x20))[2], raw[0x30 + c - 0x20], hex(c))

	def test_sjis(self):
		raw = self.check(iplfont.OUT_SJIS, 0x4D000, 1, iplfont.SJIS_GLYPHS, 9)
		#full width vertical bar , box drawing vertical : thin stems at full intensity
		for n in (0x22, 0x1ED):
			self.assertEqual(peak(cell(raw, n)), 3, hex(n))
		#box drawing (0x849F-0x84BE) : lines reach the cell edges so neighbours join
		for n in range(0x1EC, 0x20C):
			g = cell(raw, n)
			self.assertEqual(peak(g), 3, hex(n))
			ends = [any(g[y][0] for y in range(24)), any(g[y][23] for y in range(24)), any(g[0]), any(g[23])]
			self.assertGreaterEqual(sum(ends), 2, hex(n))
		self.assertEqual(bbox(cell(raw, 0x1EC)), (0, 12, 23, 12))
		self.assertEqual(bbox(cell(raw, 0x1ED))[1::2], (0, 23))
		self.assertEqual(bbox(cell(raw, 0x1F6)), (0, 0, 23, 23))
		#a horizontal and a vertical light line meet in the same pixel row/column as their neighbours
		self.assertEqual(cell(raw, 0x1EC)[12], cell(raw, 0x1F6)[12])
		self.assertEqual([r[11] for r in cell(raw, 0x1ED)], [r[11] for r in cell(raw, 0x1F6)])

	def test_sjis_order(self):
		o = iplfont.sjis_order()
		self.assertEqual(o[0], ("\u3000", False))
		self.assertEqual(o[0x20C + 0x21], ("A", True))
		self.assertEqual(o[0x26B], ("\uFF61", True))
		#0x889F , the first level 1 kanji
		self.assertEqual(o[0x2BE + 0x5E], ("\u4E9C", False))
		self.assertEqual(o[-1][0], b"\x98\x72".decode("shift_jis"))


@unittest.skipUnless(have_fonts(), "needs pillow %s (freetype %s) and the fonts in %s (iplfont.py --fetch)" % (iplfont.PILLOW, iplfont.FREETYPE, CACHE))
class Render(unittest.TestCase):
	def test_ansi(self):
		raw, z = iplfont.gen_ansi(CACHE)
		self.assertEqual(yay0.decode(open(iplfont.OUT_ANSI, "rb").read()), raw)

	def test_sjis(self):
		raw, z = iplfont.gen_sjis(CACHE)
		self.assertEqual(yay0.decode(open(iplfont.OUT_SJIS, "rb").read()), raw)


if __name__ == "__main__":
	unittest.main()
