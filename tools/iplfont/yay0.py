#yay0 , the lz container of the ipl rom fonts (own encoder + decoder , written from the format description)
#all big endian :
#  0x00 'Yay0'
#  0x04 decoded size
#  0x08 offset of the link stream (u16 entries)
#  0x0C offset of the chunk stream (bytes)
#  0x10 mask stream , u32 words , bits taken msb first
#mask bit 1 : the next chunk byte is copied out
#mask bit 0 : the next link entry l : back distance (l & 0xFFF) + 1 , length (l >> 12) + 2 ,
#             or when l >> 12 is 0 the next chunk byte + 18 (so 3..273 bytes , distance 1..4096)
#decoding ends once the decoded size is out , the rest of the last mask word is ignored
import struct

MIN = 3
MAX = 0x111
WIN = 0x1000


def decode(b):
	if b[:4] != b"Yay0":
		raise ValueError("yay0: bad magic")
	size, lo, co = struct.unpack(">III", b[4:16])
	out = bytearray()
	mo = 16
	bits = 0
	m = 0
	while len(out) < size:
		if bits == 0:
			m = struct.unpack(">I", b[mo:mo + 4])[0]
			mo += 4
			bits = 32
		if m & 0x80000000:
			out.append(b[co])
			co += 1
		else:
			l = (b[lo] << 8) | b[lo + 1]
			lo += 2
			d = (l & 0xFFF) + 1
			n = l >> 12
			if n == 0:
				n = b[co] + 0x12
				co += 1
			else:
				n += 2
			if d > len(out):
				raise ValueError("yay0: link before the start")
			for i in range(n):
				out.append(out[-d])
		m = (m << 1) & 0xFFFFFFFF
		bits -= 1
	if len(out) != size:
		raise ValueError("yay0: link past the end")
	return bytes(out)


#longest match at p , hash chains over 3 byte keys , the nearest one wins a tie
def _match(src, p, head, prev, depth):
	end = min(len(src), p + MAX)
	if end - p < MIN:
		return 0, 0
	best = 0
	bd = 0
	c = head.get(src[p:p + 3], -1)
	while c >= 0 and p - c <= WIN and depth:
		if src[c + best] == src[p + best]:
			n = 0
			while p + n < end and src[c + n] == src[p + n]:
				n += 1
			if n > best:
				best = n
				bd = p - c
				if n == end - p:
					break
		c = prev[c]
		depth -= 1
	if best < MIN:
		return 0, 0
	return best, bd


def encode(src, depth=512):
	src = bytes(src)
	head = {}
	prev = [-1] * len(src)
	masks = []
	links = bytearray()
	chunks = bytearray()
	m = 0
	nb = 0

	def bit(v):
		nonlocal m, nb
		m = (m << 1) | v
		nb += 1
		if nb == 32:
			masks.append(m)
			m = 0
			nb = 0

	def ins(i):
		if i + 3 <= len(src):
			k = src[i:i + 3]
			prev[i] = head.get(k, -1)
			head[k] = i

	p = 0
	while p < len(src):
		n, d = _match(src, p, head, prev, depth)
		done = False
		#lazy : a longer match one byte on wins over this one
		if n and n < MAX:
			ins(p)
			done = True
			n2, d2 = _match(src, p + 1, head, prev, depth)
			if n2 > n:
				bit(1)
				chunks.append(src[p])
				p += 1
				n, d = n2, d2
				done = False
		if not done:
			ins(p)
		if n:
			bit(0)
			if n >= 0x12:
				links += struct.pack(">H", d - 1)
				chunks.append(n - 0x12)
			else:
				links += struct.pack(">H", ((n - 2) << 12) | (d - 1))
			for i in range(p + 1, p + n):
				ins(i)
			p += n
		else:
			bit(1)
			chunks.append(src[p])
			p += 1
	if nb:
		masks.append(m << (32 - nb))
	lo = 16 + 4 * len(masks)
	co = lo + len(links)
	out = b"Yay0" + struct.pack(">III", len(src), lo, co)
	out += b"".join(struct.pack(">I", w) for w in masks) + bytes(links) + bytes(chunks)
	#4 byte multiple
	return out + bytes(-len(out) & 3)
