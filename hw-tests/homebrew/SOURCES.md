# Homebrew sources

The DOLs are in the [nullgc-homebrew-bins](https://github.com/skmp/nullgc-homebrew-bins) submodule at `bins/` (`git submodule update --init hw-tests/homebrew/bins`). It has each DOL unmodified, its GPLv2 text and the corresponding source archives; its `SOURCES.md` lists the upstream URLs and sha256s.

| File | Upstream | License | Source code |
|---|---|---|---|
| `bins/240p/240pSuite-1.10b.dol` | [GameCube-240pSuite-1.10b.zip](https://sourceforge.net/projects/testsuite240p/files/OldFiles/Gamecube/) (SourceForge, Artemio Urbina) | GPLv2 or later | [ArtemioUrbina/240pTestSuite](https://github.com/ArtemioUrbina/240pTestSuite) at 574873c, `240psuite/Wii`; in `bins/240p/source/` |
| `bins/swiss/swiss_r2174.dol` | [swiss_r2174.tar.xz](https://github.com/emukidid/swiss-gc/releases/tag/v0.7.0) (emukidid/swiss-gc v0.7.0) | GPL-2.0; bundled libraries' licenses in `bins/swiss/Licenses/` | [emukidid/swiss-gc](https://github.com/emukidid/swiss-gc) at tag v0.7.0, plus its littlefs submodule; in `bins/swiss/source/` |

ctest runs each one as `hb_240p` / `hb_swiss`: `nullGC_headless` with a cycle cap, passing when it reaches the known stop and exits 0 (both stop at the unimplemented `rfi`). That is within the first ~125 ops, so for now this only tests the DOL loader and early startup. Once `rfi` is implemented the stop moves and the expected line in `CMakeLists.txt` has to follow.

Notes:
- 240p 1.10b is a plain DOL loaded at 0x80003100 with contiguous sections. It is the older build, which has a direct download; newer builds (1.19) are on [itch.io](https://artemiourbina.itch.io/240p-test-suite) and have no stable URL.
- Swiss's DOL is a compressed loader at 0x802C7EA0. To run it, LoadDol has to parse the DOL header.
- Other GPL GameCube projects (gekkoboot, ac-exploit-gc) release no plain DOL, only IPL/GCI/UF2 images, so they are left out.
- [devkitPro/gamecube-examples](https://github.com/devkitPro/gamecube-examples) has no license file, so its binaries aren't in the submodule. Build them yourself with devkitPPC to try them.
