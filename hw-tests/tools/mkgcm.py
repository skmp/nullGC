#!/usr/bin/env python3
#mkgcm: gamecube disc image (gcm) from a DOL , our own apploader and small text files , for the di/boot hw-tests
#usage: mkgcm.py [--apploader app.elf] [--id GAMEID] [--name NAME] [--region N] [--text NAME=CONTENT]... in.dol out.gcm
#layout (public gcm format , all big endian):
#  0x0000 disc header (0x440) : game id (6 chars) , magic 0xC2339F3D at 0x1C , name at 0x20 ,
#         0x420 main dol offset , 0x424 fst offset , 0x428 fst size , 0x42C max fst size
#  0x0440 bi2 (0x2000) : 0x04 simulated memory size , 0x18 region (0 japan , 1 america , 2 europe)
#  0x2440 apploader : date[0x10] , entry , size , trailer size , pad , code (loaded to 0x81200000)
#  then the dol , the fst (root + one entry per --text file , then the names) and the file data
#no padding to the full disc size , nullGC reads past the end of the file as 0s
#without --apploader the apploader is empty (a disc boot then fails , a dol + disc run still works)
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import elf2dol

GCM_MAGIC = 0xC2339F3D
HDR_SIZE = 0x440
BI2_OFS = 0x440
BI2_SIZE = 0x2000
APP_OFS = 0x2440
APP_HDR = 0x20
APP_BASE = 0x81200000
APP_MAX = 0x100000
APP_DATE = b"2026/01/01"


def die(msg):
	sys.stderr.write("mkgcm: %s\n" % msg)
	sys.exit(1)


def align(v, a):
	return (v + a - 1) & ~(a - 1)


def apploader_image(path):
	entry, segs, bss_addr, bss_size = elf2dol.read_elf(path)
	if bss_size:
		die("%s: apploader has bss , keep it file backed (apploader.ld)" % path)
	if not segs:
		die("%s: no loadable segments" % path)
	lo = min(s[0] for s in segs)
	hi = max(s[0] + len(s[2]) for s in segs)
	if lo != APP_BASE or hi - lo > APP_MAX:
		die("%s: apploader must sit at 0x%08X , up to 0x%X bytes" % (path, APP_BASE, APP_MAX))
	img = bytearray(align(hi - lo, 32))
	for addr, x, b in segs:
		img[addr - lo:addr - lo + len(b)] = b
	if not (lo <= entry < hi):
		die("%s: entry 0x%08X outside the image" % (path, entry))
	return entry, bytes(img)


def make_fst(files, data_ofs):
	#root dir entry , then one file entry each , then the name table
	names = bytearray()
	ents = bytearray(struct.pack(">III", 0x01000000, 0, len(files) + 1))
	ofs = data_ofs
	placed = []
	for name, content in files:
		ents += struct.pack(">III", len(names), ofs, len(content))
		names += name.encode("ascii") + b"\0"
		placed.append((ofs, content))
		ofs = align(ofs + len(content), 32)
	return bytes(ents + names), placed


def main():
	a = sys.argv[1:]
	app = None
	gid = "NULL01"
	name = "nullGC hw-test disc"
	region = 1
	files = []
	while a and a[0].startswith("--"):
		o = a.pop(0)
		if not a:
			die("%s needs a value" % o)
		v = a.pop(0)
		if o == "--apploader":
			app = v
		elif o == "--id":
			gid = v
		elif o == "--name":
			name = v
		elif o == "--region":
			region = int(v, 0)
		elif o == "--text":
			if "=" not in v:
				die("--text NAME=CONTENT")
			n, c = v.split("=", 1)
			files.append((n, c.encode("ascii")))
		else:
			die("unknown option %s" % o)
	if len(a) != 2:
		sys.stderr.write("usage: mkgcm.py [--apploader app.elf] [--id GAMEID] [--name NAME] [--region N] [--text NAME=CONTENT]... in.dol out.gcm\n")
		sys.exit(2)
	if len(gid) != 6:
		die("game id must be 6 chars")

	dol = open(a[0], "rb").read()
	secs, bss_addr, bss_size, entry = elf2dol.parse_dol(dol)
	#our apploader dmas the sections as they are , the di wants 32 byte aligned memory addresses
	for sname, off, addr, size in secs:
		if addr & 31 or off & 3:
			die("%s: %s at 0x%08X (file 0x%X) not dma aligned" % (a[0], sname, addr, off))

	app_entry, app_img = 0, b""
	if app:
		app_entry, app_img = apploader_image(app)

	dol_ofs = align(APP_OFS + APP_HDR + len(app_img), 0x100)
	fst_ofs = align(dol_ofs + len(dol), 0x100)
	fst_len = 12 * (len(files) + 1) + sum(len(n) + 1 for n, c in files)
	fst, placed = make_fst(files, align(fst_ofs + fst_len, 32))
	assert len(fst) == fst_len
	end = max([fst_ofs + len(fst)] + [o + len(c) for o, c in placed])

	img = bytearray(align(end, 32))
	hdr = bytearray(HDR_SIZE)
	hdr[0:6] = gid.encode("ascii")
	struct.pack_into(">I", hdr, 0x1C, GCM_MAGIC)
	nb = name.encode("ascii")[:0x3DF]
	hdr[0x20:0x20 + len(nb)] = nb
	struct.pack_into(">IIII", hdr, 0x420, dol_ofs, fst_ofs, len(fst), len(fst))
	img[0:HDR_SIZE] = hdr

	struct.pack_into(">I", img, BI2_OFS + 0x04, 0x01800000)
	struct.pack_into(">I", img, BI2_OFS + 0x18, region)

	img[APP_OFS:APP_OFS + len(APP_DATE)] = APP_DATE
	struct.pack_into(">III", img, APP_OFS + 0x10, app_entry, len(app_img), 0)
	img[APP_OFS + APP_HDR:APP_OFS + APP_HDR + len(app_img)] = app_img

	img[dol_ofs:dol_ofs + len(dol)] = dol
	img[fst_ofs:fst_ofs + len(fst)] = fst
	for o, c in placed:
		img[o:o + len(c)] = c
	open(a[1], "wb").write(img)


if __name__ == "__main__":
	main()
