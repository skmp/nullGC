#!/usr/bin/env python3
# reference model for hw-tests/tests/vi_xfb.S , independent of nullGC's vi/video_out code :
# builds the test frame the dol writes , cuts the fields the vi scans out of it and prints their crc32
# (zlib's , over the yuyv bytes line after line , what nullGC_headless --frame-crc prints)
#   vi_xfb_ref.py           print the crcs
#   vi_xfb_ref.py --check   the crcs must be the //ngc-expect-stdout lines of vi_xfb.S (ctest)
import os
import re
import sys
import zlib

W, H = 640, 480
LINE = W * 2


def frame():
    b = bytearray(LINE * H)
    for y in range(H):
        for p in range(W // 2):
            o = y * LINE + p * 4
            b[o + 0] = (2 * p + y) & 0xFF
            b[o + 1] = (p ^ y) & 0xFF
            b[o + 2] = (2 * p + 1 + y) & 0xFF
            b[o + 3] = (p + 3 * y) & 0xFF
    return bytes(b)


# field : first byte (offset in the frame) , bytes per line (width*2) , stride , lines
def field(fb, start, n, stride, lines):
    return b"".join(fb[start + i * stride:start + i * stride + n] for i in range(lines))


def crcs():
    fb = frame()
    return [
        # 480i : top field (TFBL , even frame lines) , bottom (BFBL = +1 line) , 640 wide , stride 2 lines
        ("480i top", zlib.crc32(field(fb, 0, LINE, 2 * LINE, 240))),
        ("480i bottom", zlib.crc32(field(fb, LINE, LINE, 2 * LINE, 240))),
        # 240p : xof 4 skips 4 pixels , wpl 20 fetches 320 -> 316 wide , stride 1 line
        ("240p xof 4", zlib.crc32(field(fb, 8, 316 * 2, LINE, 240))),
    ]


def main():
    c = crcs()
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "vi_xfb.S")
        want = set()
        with open(src) as f:
            for l in f:
                m = re.match(r"\s*//ngc-expect-stdout: vi: field \[0-9\]\+ crc 0x([0-9A-F]{8})\s*$", l)
                if m:
                    want.add(int(m.group(1), 16))
        got = set(v for _, v in c)
        if want != got:
            print("vi_xfb.S expects %s , the model gives %s" % (
                sorted("0x%08X" % v for v in want), sorted("0x%08X" % v for v in got)))
            return 1
        print("ok")
        return 0
    for n, v in c:
        print("%-12s 0x%08X" % (n, v))
    return 0


if __name__ == "__main__":
    sys.exit(main())
