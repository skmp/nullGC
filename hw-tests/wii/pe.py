#!/usr/bin/env python3
#the pe interrupt register : a token interrupt + a draw done left pending , then steps on 0xCC00100A , w/ what it and the
#pi lines read after each . nothing is unmasked in the pi , the cpu takes no interrupt
#pe.py [nullgc_headless exe [args]] , w/o an exe on the wii at $WII . exit 1 if a step isn't as below
import struct
import sys

import emu
import gx

RD, OR = 1 << 31, 1 << 30
TOKEN, FINISH = 0x200, 0x400
BOTH = TOKEN | FINISH

#(step , isr , pi lines)
#wii : a wii gave these (docs/hw/PE.md) , rule : what follows from them , predicted first , then a wii gave the same
SEQ = {
	"wii , acks": ((RD, 3, BOTH), (OR | 4, 3, FINISH), (OR | 8, 3, 0)),
	"wii , disabled between": ((RD, 3, BOTH), (0, 0, 0), (3, 3, BOTH), (OR | 4, 3, FINISH), (OR | 8, 3, 0)),
	"rule , one enable": ((1, 1, TOKEN), (2, 2, FINISH), (3, 3, BOTH), (0xF, 3, 0)),
	"rule , finish acked first": ((OR | 8, 3, TOKEN), (OR | 4, 3, 0)),
	"rule , acked while disabled": ((0, 0, 0), (4, 0, 0), (3, 3, FINISH), (0, 0, 0), (8, 0, 0), (3, 3, 0)),
	"rule , written back as read": ((OR, 3, BOTH), (OR, 3, BOTH), (0xF, 3, 0)),
}


#-> (done , token reg) , [(isr , pi intsr)]
def steps(t, seq, token=0x7777):
	s = gx.Stream()
	#the sdk's pair : token + interrupt , then the token alone
	s.bp(0x48, token)
	s.bp(0x47, token)
	s.finish()
	b = bytes(s.b)
	t.write(gx.CODE, gx.K)
	t.write(gx.SRC, b)
	v = list(seq) + [0] * (48 - len(seq))
	t.write(gx.REQ, struct.pack(">4I", 1 | 8, gx.SRC, len(b), len(seq)) + struct.pack(">48I", *v) + bytes(20))
	r = t.call(gx.CODE, (gx.REQ,), secs=15)
	if r[0]:
		raise RuntimeError("pe : vector %X at %08X" % (r[0], r[2]))
	o = struct.unpack(">53I", t.read(gx.REQ + 16, 212))
	return (o[48], o[51]), [(x >> 16, x & 0xFFFF) for x in o[:len(seq)]]


def main(a):
	if a:
		t = emu.Emu(a[0], a[1:])
	else:
		import wiimon
		t = wiimon.Wii()
	bad = 0
	for n, seq in SEQ.items():
		q, r = steps(t, [x[0] for x in seq])
		print("%s : done %d token %04X" % ((n,) + q))
		bad += q != (1, 0x7777)
		for (v, isr, pi), g in zip(seq, r):
			ok = (isr, pi) == (g[0], g[1] & BOTH)
			bad += not ok
			print("  %-10s isr %04X pi %04X%s" % ("read" if v & RD else "%s %X" % ("or" if v & OR else "write", v & 0xFFFF), *g,
				"" if ok else "  want %04X %04X" % (isr, pi)))
	print("pe : %s" % ("%d wrong" % bad if bad else "ok"))
	return bad != 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
