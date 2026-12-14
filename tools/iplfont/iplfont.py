#!/usr/bin/env python3
#iplfont: replacement ipl rom fonts for nullGC , rendered from open fonts (see README.md)
#writes src/gc/exi/iplfont_ansi.bin + iplfont_sjis.bin , the yay0 blobs the exi ipl device serves at
#0x1FCF00 (ansi) and 0x1AFF00 (sjis)
#usage: iplfont.py [--fetch] [--check] [--cache dir]
#  --fetch  download the pinned source fonts into the cache (sha256 checked)
#  --check  regenerate and compare w/ the committed blobs , needs the pinned pillow (requirements.txt)
import os
import sys
import io
import struct
import hashlib
import tarfile
import argparse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import yay0

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out_dir = os.path.join(root, "src", "gc", "exi")
OUT_ANSI = os.path.join(out_dir, "iplfont_ansi.bin")
OUT_SJIS = os.path.join(out_dir, "iplfont_sjis.bin")

#exact bytes depend on freetype/harfbuzz , pinned through the pillow wheel (bundles both)
PILLOW = "12.3.0"
FREETYPE = "2.14.3"

#name : url , sha256 of the download , member (in a tar) , sha256 of the font file
FONTS = {
	"DejaVuSans.ttf": ("https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2",
		"fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7",
		"dejavu-fonts-ttf-2.37/ttf/DejaVuSans.ttf",
		"7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954"),
	"NotoSansJP-Regular.otf": ("https://raw.githubusercontent.com/notofonts/noto-cjk/Sans2.004/Sans/SubsetOTF/JP/NotoSansJP-Regular.otf",
		"dff723ba59d57d136764a04b9b2d03205544f7cd785a711442d6d2d085ac5073",
		None,
		"dff723ba59d57d136764a04b9b2d03205544f7cd785a711442d6d2d085ac5073"),
}

#rom regions (the sdk reads these whole)
ROM_ANSI = (0x1FCF00, 0x3000)
ROM_SJIS = (0x1AFF00, 0x4D000)

#sheet layout , both fonts : 24x24 cells , 21x21 per 512x512 i4 sheet
CELL = 24
COLS = 21
ROWS = 21
SHEET_W = 512
SHEET_H = 512
SHEET_I4 = SHEET_W * SHEET_H // 2
GX_TF_I4 = 0
#the 2 bit levels -> i4 , both nibbles (the sdk masks the one it needs)
LEVELS = (0x00, 0x55, 0xAA, 0xFF)

#ansi : windows-1252 0x20-0xFF , glyph = code - 0x20 , dejavu sans 18 px , baseline at row 19
ANSI_FIRST = 0x20
ANSI_LAST = 0xFF
ANSI_PX = 18
ANSI_BASE = 19

#sjis : noto sans jp 22 px , baseline at row 20 (the cjk em box is 0.88/0.12 around it)
SJIS_PX = 22
SJIS_BASE = 20
SJIS_GLYPHS = 3761
SJIS_HALF = 0x20C
SJIS_KANA = 0x26B
SJIS_KANJI = 0x2BE


def font_path(cache, name):
	return os.path.join(cache, name)


def sha(b):
	return hashlib.sha256(b).hexdigest()


def fetch(cache):
	os.makedirs(cache, exist_ok=True)
	for name, (url, dsha, member, fsha) in FONTS.items():
		p = font_path(cache, name)
		if os.path.exists(p) and sha(open(p, "rb").read()) == fsha:
			continue
		print("iplfont: fetching " + url)
		d = urllib.request.urlopen(url, timeout=120).read()
		if sha(d) != dsha:
			sys.exit("iplfont: sha256 mismatch for " + url)
		if member:
			d = tarfile.open(fileobj=io.BytesIO(d)).extractfile(member).read()
		if sha(d) != fsha:
			sys.exit("iplfont: sha256 mismatch for " + name)
		with open(p + ".tmp", "wb") as f:
			f.write(d)
		os.replace(p + ".tmp", p)


def load_font(cache, name, px):
	from PIL import ImageFont
	p = font_path(cache, name)
	if not os.path.exists(p):
		sys.exit("iplfont: no %s in %s , run with --fetch" % (name, cache))
	if sha(open(p, "rb").read()) != FONTS[name][3]:
		sys.exit("iplfont: %s is not the pinned version" % p)
	return ImageFont.truetype(p, px, layout_engine=ImageFont.Layout.RAQM)


def versions_ok():
	import PIL
	from PIL import features
	return PIL.__version__ == PILLOW and features.version("freetype2") == FREETYPE and features.check("raqm")


#8 bit coverage -> 2 bit level
def level(v):
	return (v * 3 + 127) // 255


#columns c , c+1 both inked and neither at the top level
def dim(row, c):
	return row[c] and row[c + 1] and level(row[c]) < 3 and level(row[c + 1]) < 3


#thin vertical stems : freetype doesn't snap them in x , so a 1 px stem off the pixel grid is split
#over 2 columns and each half rounds down to a dim level . 4+ rows where the same 2 dim columns are
#the whole ink run are a stem , its ink moves into the darker column (the stem shifts < 1/2 px) .
#the rows above/below where the 2 columns are still dim (the stem touching other strokes) go along
def snap_stems(px):
	for c in range(CELL - 1):
		y = 0
		while y < CELL:
			n = 0
			while y + n < CELL and dim(px[y + n], c) and (c == 0 or px[y + n][c - 1] == 0) and (c + 2 == CELL or px[y + n][c + 2] == 0):
				n += 1
			if n >= 4:
				rows = px[y:y + n]
				d, o = (c, c + 1) if sum(r[c] for r in rows) >= sum(r[c + 1] for r in rows) else (c + 1, c)
				y0, y1 = y, y + n
				while y0 > 0 and dim(px[y0 - 1], c):
					y0 -= 1
				while y1 < CELL and dim(px[y1], c):
					y1 += 1
				for r in px[y0:y1]:
					t = r[c] + r[c + 1]
					r[d] = min(255, t)
					r[o] = t - r[d]
				n = y1 - y
			y += max(n, 1)


#one glyph : 24x24 2 bit levels (rows of lists) , advance width , right edge of the ink (0 if none)
#x : left edge of the pen , feats : opentype features (hwid / fwid)
def render(font, ch, base, x=0, feats=None):
	from PIL import Image, ImageDraw
	im = Image.new("L", (CELL, CELL), 0)
	adv = 0
	if ch is not None:
		adv = font.getlength(ch, features=feats)
		l, t, r, b = font.getbbox(ch, features=feats, anchor="ls")
		#a glyph past the cell edges moves in (a few tall/deep ones)
		if x + r > CELL:
			x = CELL - r
		if x + l < 0:
			x = -l
		if base + b > CELL:
			base = CELL - b
		if base + t < 0:
			base = -t
		ImageDraw.Draw(im).text((x, base), ch, fill=255, font=font, anchor="ls", features=feats)
	px = im.tobytes()
	px = [list(px[y * CELL:y * CELL + CELL]) for y in range(CELL)]
	snap_stems(px)
	g = [[level(v) for v in row] for row in px]
	ink = max([i + 1 for row in g for i in range(CELL) if row[i]] + [0])
	return g, adv, ink


def ansi_glyphs(cache):
	font = load_font(cache, "DejaVuSans.ttf", ANSI_PX)
	gl = []
	for c in range(ANSI_FIRST, ANSI_LAST + 1):
		try:
			ch = bytes([c]).decode("cp1252")
		except UnicodeDecodeError:
			ch = None
		#control/undefined : blank , a space wide
		if ch is not None and (c == 0x7F or ch == "\u00A0"):
			ch = " "
		#soft hyphen : raqm drops it , drawn as a hyphen
		if ch == "\u00AD":
			ch = "-"
		g, adv, ink = render(font, ch, ANSI_BASE)
		if ch is None:
			adv = font.getlength(" ")
		w = int(adv + 0.5)
		#moved right to fit the cell : wide enough for its ink
		if ch is not None and font.getbbox(ch, anchor="ls")[0] < 0:
			w = max(w, ink)
		gl.append((g, min(CELL, w)))
	return gl


#the sdk's sjis glyph order (code -> glyph is in the sdk , the rom font has to match it) :
#  0x000-0x20B  the jis x 0208 non kanji (sjis 0x8140-0x84BE) , assigned cells in code order
#  0x20C-0x26A  half width 0x20-0x7E (jis x 0201 roman : 0x5C yen , 0x7E a tilde here)
#  0x26B-0x2A9  half width katakana 0xA1-0xDF
#  0x2AA-0x2BD  unused
#  0x2BE-       level 1 kanji , 188 a lead byte from 0x8840 (trail 0x7F skipped) up to 0x9872 ,
#               the cells before 0x889F unused
#returns (unicode char or None , half width)
def sjis_order():
	o = []
	for lead in range(0x81, 0x85):
		for t in range(0x40, 0xFD):
			if t == 0x7F:
				continue
			try:
				o.append((bytes([lead, t]).decode("shift_jis"), False))
			except UnicodeDecodeError:
				pass
	assert len(o) == SJIS_HALF
	for c in range(0x20, 0x7F):
		o.append(({0x5C: "\u00A5"}.get(c, chr(c)), True))
	for c in range(0xA1, 0xE0):
		o.append((chr(0xFF61 + c - 0xA1), True))
	o += [(None, False)] * (SJIS_KANJI - len(o))
	for lead in range(0x88, 0x99):
		for t in range(0x40, 0xFD):
			if t == 0x7F:
				continue
			ch = None
			if (lead << 8 | t) >= 0x889F:
				try:
					ch = bytes([lead, t]).decode("shift_jis")
				except UnicodeDecodeError:
					pass
			o.append((ch, False))
	o = o[:SJIS_GLYPHS]
	assert len(o) == SJIS_GLYPHS
	return o


#box drawing (sjis 0x849F-0x84BE) : the font's lines stop short of the 24 px cell and thin ones
#fall between pixels , so the cells are drawn here : the arms the font has (none , light , heavy
#from how thick it is 3 px in from each edge) as 1 or 3 px lines through the centre to the edges
def box(g):
	def arm(px):
		n = sum(1 for p in px if p)
		return 0 if n == 0 else 1 if n < 3 else 3
	mid = range(8, 17)
	left = arm(g[y][3] for y in mid)
	right = arm(g[y][CELL - 4] for y in mid)
	up = arm(g[3][x] for x in mid)
	down = arm(g[CELL - 4][x] for x in mid)
	cx, cy = 11, 12
	o = [[0] * CELL for y in range(CELL)]
	def fill(x0, x1, y0, y1):
		for y in range(y0, y1 + 1):
			for x in range(x0, x1 + 1):
				o[y][x] = 3
	#an arm runs from the edge over the centre , as wide as the line across it is thick
	hv = max(up, down) // 2
	hh = max(left, right) // 2
	if left:
		fill(0, cx + hv, cy - left // 2, cy + left // 2)
	if right:
		fill(cx - hv, CELL - 1, cy - right // 2, cy + right // 2)
	if up:
		fill(cx - up // 2, cx + up // 2, 0, cy + hh)
	if down:
		fill(cx - down // 2, cx + down // 2, cy - hh, CELL - 1)
	return o


def sjis_glyphs(cache):
	font = load_font(cache, "NotoSansJP-Regular.otf", SJIS_PX)
	#noto lacks a few (0x81E0) : those from dejavu sans
	alt = load_font(cache, "DejaVuSans.ttf", SJIS_PX)
	nodef = {}
	gl = []
	for ch, half in sjis_order():
		if ch is None:
			gl.append((render(font, None, SJIS_BASE)[0], CELL))
			continue
		w = CELL // 2 if half else CELL
		feats = ["hwid"] if half else ["fwid"]
		f = font
		if half not in nodef:
			nodef[half] = render(font, "\U0010FFFD", SJIS_BASE, 0, feats)[0]
		if render(font, ch, SJIS_BASE, 0, feats)[0] == nodef[half]:
			f = alt
			feats = None
		#centered in its width (proportional forms w/o a fixed width one)
		x = max(0, (w - f.getlength(ch, features=feats)) / 2)
		g = render(f, ch, SJIS_BASE, int(x + 0.5), feats)[0]
		if "\u2500" <= ch <= "\u257F":
			g = box(g)
		gl.append((g, w))
	return gl


#2 bit sheets in the i4 tile order : 8x8 tiles , 16 bytes each , a byte 4 pixels msb first
def pack_sheets(gl, nsheets):
	per = COLS * ROWS
	tile_row = SHEET_W // 8 * 16
	sheets = bytearray(nsheets * SHEET_I4 // 2)
	for n, (g, w) in enumerate(gl):
		s = n // per
		r = n % per // COLS
		c = n % COLS
		base = s * SHEET_I4 // 2
		for y in range(CELL):
			Y = r * CELL + y
			row = g[y]
			for x in range(CELL):
				v = row[x]
				if v:
					X = c * CELL + x
					o = base + Y // 8 * tile_row + X // 8 * 16 + Y % 8 * 2 + X % 8 // 4
					sheets[o] |= v << (6 - 2 * (X % 4))
	return bytes(sheets)


#header (big endian , 0x30 bytes) + width table + 2 bit sheets , then yay0
def build(ftype, first, last, inval, ascent, gl, nsheets):
	n = len(gl)
	img = (0x30 + n + 31) & ~31
	full = nsheets * SHEET_I4
	hdr = struct.pack(">10HIHHHHHHII4B",
		ftype, first, last, inval, ascent, CELL - ascent, max(w for g, w in gl), 2, CELL, CELL,
		SHEET_I4, GX_TF_I4, COLS, ROWS, SHEET_W, SHEET_H, 0x30, img, full, *LEVELS)
	assert len(hdr) == 0x30
	raw = hdr + bytes(w for g, w in gl)
	raw += bytes(img - len(raw)) + pack_sheets(gl, nsheets)
	return raw, yay0.encode(raw)


def gen_ansi(cache):
	gl = ansi_glyphs(cache)
	return build(0, ANSI_FIRST, ANSI_LAST, ANSI_FIRST, ANSI_BASE, gl, 1)


def gen_sjis(cache):
	gl = sjis_glyphs(cache)
	nsheets = (len(gl) + COLS * ROWS - 1) // (COLS * ROWS)
	return build(1, 0x8140, 0x9872, 0x8140, SJIS_BASE, gl, nsheets)


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument("--fetch", action="store_true")
	ap.add_argument("--check", action="store_true")
	ap.add_argument("--cache", default=os.environ.get("NGC_IPLFONT_CACHE", os.path.expanduser("~/.cache/nullgc-iplfont")))
	a = ap.parse_args()
	if a.fetch:
		fetch(a.cache)
	if not versions_ok():
		import PIL
		from PIL import features
		msg = "iplfont: need pillow %s (freetype %s , raqm) for the exact bytes , got %s (freetype %s , raqm %s)" % (
			PILLOW, FREETYPE, PIL.__version__, features.version("freetype2"), features.check("raqm"))
		if a.check:
			sys.exit(msg)
		print(msg + " , the output will differ")
	bad = 0
	for name, fn, out, (rom, room) in (("ansi", gen_ansi, OUT_ANSI, ROM_ANSI), ("sjis", gen_sjis, OUT_SJIS, ROM_SJIS)):
		raw, z = fn(a.cache)
		if yay0.decode(z) != raw:
			sys.exit("iplfont: yay0 round trip failed")
		if len(z) > room:
			sys.exit("iplfont: %s is 0x%X bytes , the rom has room for 0x%X" % (name, len(z), room))
		print("iplfont: %s 0x%X -> 0x%X bytes (rom 0x%06X , room 0x%X)" % (name, len(raw), len(z), rom, room))
		if a.check:
			old = open(out, "rb").read() if os.path.exists(out) else b""
			if old != z:
				print("iplfont: %s is stale , run tools/iplfont/iplfont.py" % os.path.relpath(out, root))
				bad = 1
		else:
			with open(out, "wb") as f:
				f.write(z)
	sys.exit(bad)


if __name__ == "__main__":
	main()
