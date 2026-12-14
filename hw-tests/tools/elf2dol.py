#!/usr/bin/env python3
#elf2dol: ELF32 big endian ppc -> gamecube DOL, and a DOL dumper
#usage: elf2dol.py in.elf out.dol | elf2dol.py --dump file.dol
import struct
import sys

DOL_HDR = 0x100
N_TEXT = 7
N_DATA = 11
MEM_LO = 0x80000000
MEM_HI = 0x81800000

PT_LOAD = 1
PF_X = 1


def die(msg):
	sys.stderr.write("elf2dol: %s\n" % msg)
	sys.exit(1)


def align(v, a):
	return (v + a - 1) & ~(a - 1)


def read_elf(path):
	f = open(path, "rb").read()
	if f[:4] != b"\x7fELF":
		die("%s: not an ELF" % path)
	if f[4] != 1 or f[5] != 2:
		die("%s: need ELF32 big endian" % path)
	(e_type, e_machine, e_version, e_entry, e_phoff, e_shoff, e_flags, e_ehsize,
		e_phentsize, e_phnum) = struct.unpack(">HHIIIIIHHH", f[16:16 + 30])
	if e_machine != 20:
		die("%s: not a ppc ELF (machine %d)" % (path, e_machine))

	segs = []
	bss_lo = None
	bss_hi = None
	for i in range(e_phnum):
		o = e_phoff + i * e_phentsize
		p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = struct.unpack(">IIIIIIII", f[o:o + 32])
		if p_type != PT_LOAD or p_memsz == 0:
			continue
		if p_filesz:
			segs.append((p_vaddr, bool(p_flags & PF_X), f[p_offset:p_offset + p_filesz]))
		if p_memsz > p_filesz:
			lo = p_vaddr + p_filesz
			hi = p_vaddr + p_memsz
			bss_lo = lo if bss_lo is None else min(bss_lo, lo)
			bss_hi = hi if bss_hi is None else max(bss_hi, hi)
	return e_entry, segs, bss_lo or 0, (bss_hi or 0) - (bss_lo or 0)


def make_dol(entry, segs, bss_addr, bss_size):
	text = [s for s in segs if s[1]]
	data = [s for s in segs if not s[1]]
	if len(text) > N_TEXT:
		die("too many text segments (%d > %d)" % (len(text), N_TEXT))
	if len(data) > N_DATA:
		die("too many data segments (%d > %d)" % (len(data), N_DATA))
	for addr, x, b in segs:
		if addr < MEM_LO or addr + len(b) > MEM_HI or addr & 3:
			die("segment at 0x%08X size 0x%X outside mem1 or unaligned" % (addr, len(b)))
	if not (MEM_LO <= entry < MEM_HI):
		die("entry 0x%08X outside mem1" % entry)

	#sizes are padded to 32 unless that would run into the next segment
	order = sorted(segs, key=lambda s: s[0])
	size = {}
	for i, (addr, x, b) in enumerate(order):
		size[addr] = align(len(b), 32)
		if i + 1 < len(order):
			size[addr] = max(len(b), min(size[addr], order[i + 1][0] - addr))

	#file offsets follow address order; small gaps are kept so the file mirrors memory
	place = {}
	off = DOL_HDR
	prev = None
	for addr, x, b in order:
		if prev is not None:
			pa, po, pend = prev
			if addr >= pend and addr - pa < 0x10000:
				off = po + (addr - pa)
			else:
				off = align(po + (pend - pa), 32)
		place[addr] = off
		prev = (addr, off, addr + size[addr])

	end = max(place[a] + size[a] for a, x, b in segs)
	out = bytearray(end)
	t_off = [0] * N_TEXT
	t_addr = [0] * N_TEXT
	t_size = [0] * N_TEXT
	d_off = [0] * N_DATA
	d_addr = [0] * N_DATA
	d_size = [0] * N_DATA
	for i, (addr, x, b) in enumerate(text):
		t_off[i], t_addr[i], t_size[i] = place[addr], addr, size[addr]
	for i, (addr, x, b) in enumerate(data):
		d_off[i], d_addr[i], d_size[i] = place[addr], addr, size[addr]
	for addr, x, b in segs:
		out[place[addr]:place[addr] + len(b)] = b
	struct.pack_into(">7I11I7I11I7I11IIII", out, 0, *(t_off + d_off + t_addr + d_addr + t_size + d_size + [bss_addr, bss_size, entry]))
	return bytes(out)


def parse_dol(b):
	if len(b) < DOL_HDR:
		die("file too small for a DOL header")
	v = struct.unpack(">7I11I7I11I7I11IIII", b[:0xE4])
	secs = []
	for i in range(N_TEXT):
		secs.append(("text%d" % i, v[i], v[18 + i], v[36 + i]))
	for i in range(N_DATA):
		secs.append(("data%d" % i, v[7 + i], v[25 + i], v[43 + i]))
	return [s for s in secs if s[3]], v[54], v[55], v[56]


def dump(path):
	b = open(path, "rb").read()
	secs, bss_addr, bss_size, entry = parse_dol(b)
	ok = True
	print("%s: %d bytes, entry 0x%08X" % (path, len(b), entry))
	for name, off, addr, size in secs:
		err = ""
		if off + size > len(b):
			err = "  <- past end of file"
		elif addr < MEM_LO or addr + size > MEM_HI:
			err = "  <- outside mem1"
		if err:
			ok = False
		print("  %-6s off 0x%06X addr 0x%08X size 0x%06X%s" % (name, off, addr, size, err))
	print("  bss         addr 0x%08X size 0x%06X" % (bss_addr, bss_size))
	if not any(addr <= entry < addr + size for name, off, addr, size in secs if name.startswith("text")):
		print("  entry is not inside a text section")
		ok = False
	#nullGC used to copy the raw file to 0x80003000, that only works when file offset == addr-0x80003000
	flat = all(addr - off == 0x80003000 for name, off, addr, size in secs)
	print("  flat at 0x80003000: %s" % ("yes" if flat else "no"))
	return 0 if ok else 1


def main():
	a = sys.argv[1:]
	if len(a) == 2 and a[0] == "--dump":
		sys.exit(dump(a[1]))
	if len(a) != 2:
		sys.stderr.write("usage: elf2dol.py in.elf out.dol\n       elf2dol.py --dump file.dol\n")
		sys.exit(2)
	entry, segs, bss_addr, bss_size = read_elf(a[0])
	if not segs:
		die("%s: no loadable segments" % a[0])
	open(a[1], "wb").write(make_dol(entry, segs, bss_addr, bss_size))


if __name__ == "__main__":
	main()
