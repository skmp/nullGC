# hw-tests

These are small freestanding Gekko test programs, built as `.dol` files. Each one runs a list of checks, writes a result block to memory and ends with `b .` (a branch to itself). The same programs run in nullGC's headless test mode and on a real GameCube.

## Building

You need a PowerPC cross gcc and python3. `powerpc64-linux-gnu-gcc` (it gets `-m32`), `powerpc-linux-gnu-gcc` and devkitPPC's `powerpc-eabi-gcc` all work. You can also set `NGC_PPC_GCC`.

    cmake -S hw-tests -B build-hw && cmake --build build-hw

`scripts/update_hwtest_bins.sh` does the same build and copies the DOLs into `bins/`.

The root CMake includes this directory with `add_subdirectory`. It exports `NGC_HW_TEST_SMOKE_DOLS` and `NGC_HW_TEST_EXT_DOLS`, and its build target is `hw_tests`.

Without a cross gcc the root CMake runs the `hw_` tests on the prebuilt DOLs in `bins/` instead (`NGC_HW_TESTS_PREBUILT`, `AUTO` by default: re-checked on every configure, used when the DOLs are not built and `bins/` is checked out). After changing a test, run `scripts/update_hwtest_bins.sh`, commit in `bins/` and bump the submodule. The build is reproducible, and CI (`hwtest-bins-fresh`) fails when `bins/` is stale.

## Layout

- `crt0.S` is the entry point. `gc.ld` links it first, at 0x80003100. It clears bss and the result block, sets up a 16KB stack, then jumps to `test_body`.
- `gc.ld` puts text at 0x80003100, data right after it, then bss and the stack. `t_result` = 0x80002000.
- `test.h` holds the result block layout and the check macros. `t_lib.S` holds `t_check`.
- `tools/elf2dol.py in.elf out.dol` makes a proper DOL (7 text + 11 data sections, bss, entry). Its file layout mirrors memory, so the old raw load at 0x80003000 also works. `elf2dol.py --dump x.dol` lists the sections.
- `tests/smoke_*.S` use only ops the interpreter already has. Checks that hit a known phase 2 CPU bug are marked `bug:`.
- `tests/ext_*.S` need ops the interpreter doesn't have yet (listed at the top of each file). nullGC stops at the first one.
- `crt0_linux.S`, `report_linux.c` build the same test bodies as linux ppc32 binaries (see Oracle).
- `bins/` is the [nullgc-hwtest-bins](https://github.com/skmp/nullgc-hwtest-bins) submodule, the DOLs prebuilt.
- `homebrew/bins/` is the [nullgc-homebrew-bins](https://github.com/skmp/nullgc-homebrew-bins) submodule, GPL homebrew DOLs with their sources. See `homebrew/SOURCES.md`.

## Result block

It sits at 0x80002000 (physical 0x2000). Every field is a big endian u32.

| Offset | Field |
|---|---|
| 0x00 | magic `NGCT` (0x4E474354), written last, after all checks |
| 0x04 | total checks run |
| 0x08 | passed |
| 0x0C | failed |
| 0x10 | id of the first failed check, 0 if none |
| 0x20 | `{id, actual, expected}` for the first 64 failures |

Ids are the first argument of `CHECK` in the source, so `grep "CHECK 23," tests/x.S` finds a failure. Id 9999 means the number of checks run didn't match the number assembled, i.e. a branch skipped some.

Writing tests: r3-r8, lr and cr0 are clobbered by every check, so keep test values in r9-r31. `CHECK_CR` reads a cr field through branches, because mfcr isn't in the interpreter yet.

## Oracle

When `qemu-ppc-static` (or `qemu-ppc`) is found, every test is also built as `<name>_linux.elf` and registered with ctest as `hw_oracle_<name>`. This runs it under `qemu-ppc -cpu 750`. All expected values pass there:

    cd build-hw && ctest

## Real hardware

Load the DOL with any DOL loader (Swiss, an SD Gecko, etc). It runs with no OS and no video, so read 0x80002000 back with a USB Gecko or a debugger. The programs only use user-level integer ops and touch nothing outside mem1.
