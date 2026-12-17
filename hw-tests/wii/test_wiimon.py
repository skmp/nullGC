#!/usr/bin/env python3
#wiimon.py run : what may hang a console is refused before it connects . no console needed
import glob
import os
import re
import sys

import wiimon

HERE = os.path.dirname(os.path.abspath(__file__))
ran = []


class Fake:
	def __init__(self, ip=None):
		ran.append("connect")


def run_test(w, path, force=False):
	if not force and wiimon.refused([path]):
		raise ValueError(path)
	ran.append(path)
	return (0,) * 9, True, 1, 1, 0, []


def go(*a):
	ran.clear()
	return wiimon.main(["run"] + list(a)), list(ran)


def check(n, got, want):
	if got != want:
		print("%s : %s , want %s" % (n, got, want))
		sys.exit(1)


real = wiimon.run_test
wiimon.Wii, wiimon.run_test = Fake, run_test
for t in ("gx_pe_irq", "gx_pe_irq_inline", "gx_pe_irq_nodelay", "gx_copy_tex", "gx_fifo", "di_read", "exi_ipl", "si_pad", "boot_disc"):
	#one of them stops the whole glob
	check(t, go("b/smoke_alu.dol", "b/%s.dol" % t), (2, []))
check("safe", go("b/smoke_alu.dol", "b/fp_vec.dol"), (0, ["connect", "b/smoke_alu.dol", "b/fp_vec.dol"]))
check("force", go("--force", "b/gx_fifo.dol"), (0, ["connect", "b/gx_fifo.dol"]))
try:
	real(None, "b/gx_pe_irq.dol")
	check("run_test", "ran", "refused")
except ValueError:
	pass
#no test that sets pe format 2 or 3 (bp 0x43) is on the list
n = 0
for s in glob.glob(HERE + "/../tests/*.S"):
	for v in re.findall(r"^\s*GX_BP\s+0x43\s*,\s*([^/\n]+)", open(s).read(), re.M):
		if eval(v) & 7 in (2, 3):
			n += 1
			check(s, wiimon.refused([s]), [s])
check("format 3 tests seen", n > 0, True)
print("wiimon : ok")
