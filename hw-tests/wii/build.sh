#!/bin/sh
#builds the wii monitor : build.sh out_dir
set -e
d=$(cd "$(dirname "$0")" && pwd)
o=${1:?out dir}
${NGC_PPC_GCC:-powerpc64-linux-gnu-gcc} -m32 -mcpu=750 -mbig-endian -O2 -Wall -ffreestanding -nostdlib -fno-pic -fno-builtin \
	-fno-stack-protector -fno-tree-loop-distribute-patterns -msoft-float -mno-sdata -Wa,-mregnames -static -no-pie $NGC_MON_FLAGS \
	-T "$d/mon.ld" -Wl,--build-id=none -o "$o/mon.elf" "$d/mon.S" "$d/mon.c"
python3 "$d/../tools/elf2dol.py" "$o/mon.elf" "$o/mon.dol"
