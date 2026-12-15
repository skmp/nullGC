# Homebrew sources

The DOLs are in the [nullgc-homebrew-bins](https://github.com/skmp/nullgc-homebrew-bins) submodule at `bins/` (`git submodule update --init hw-tests/homebrew/bins`). Its `README.md` lists every program and its license, and its `SOURCES.md` lists the upstream URLs, commits, the build image digest and the sha256 of every file.

| Dir | Upstream | License | Source code |
|---|---|---|---|
| `bins/240p/` | [GameCube-240pSuite-1.10b.zip](https://sourceforge.net/projects/testsuite240p/files/OldFiles/Gamecube/) (SourceForge, Artemio Urbina), unmodified | GPLv2 or later | [ArtemioUrbina/240pTestSuite](https://github.com/ArtemioUrbina/240pTestSuite) at 574873c, `240psuite/Wii`; in `bins/240p/source/` |
| `bins/swiss/` | [swiss_r2174.tar.xz](https://github.com/emukidid/swiss-gc/releases/tag/v0.7.0) (emukidid/swiss-gc v0.7.0), unmodified | GPL-2.0; bundled libraries' licenses in `bins/swiss/Licenses/` | [emukidid/swiss-gc](https://github.com/emukidid/swiss-gc) at tag v0.7.0, plus its littlefs submodule; in `bins/swiss/source/` |
| `bins/grrlib/` | [GRRLIB](https://github.com/GRRLIB/GRRLIB) v4.6.1, the GameCube 3D examples, built by `bins/build/build.sh` | MIT, plus the linked libraries' licenses in each `LICENSE` | `bins/grrlib/source/` |
| `bins/opengx/` | [opengx](https://github.com/devkitPro/opengx) v0.17.0 examples (SDL2 + OpenGL), built by `bins/build/build.sh` | BSD-3 (gl2gears: MIT), plus the linked libraries' licenses in each `LICENSE` | `bins/opengx/source/` |

`bins/build/build.sh` rebuilds the grrlib/opengx DOLs from the pinned sources in a digest pinned devkitPPC docker image; the build is reproducible (same sha256 every run).

ctest (`CMakeLists.txt`, `hb_*`):
- `hb_240p`: runs a fixed number of cycles with `--trace-mmio`, passes when the last register access is the expected idle spin.
- `hb_240p_menu`, `hb_swiss` and one `hb_<name>` per 3D demo: frame CRCs at given VI fields with `--gx-inline` (`--rtc 0` for Swiss and the demos). `_threaded` runs the threaded GX consumer and must give the same fields. In `NGC_GX_WEBGPU` builds `_webgpu` and `_cmp` (software and WebGPU EFBs compared, label `webgpu`) run again.
- The 3D demos are checked at fields 29 and 30, when every scene is up; unlimited3d at 399 and 400, after its 2D intro; `hb_3D_Light1_ab` at 40 and 100, `hb_3D_Light3_a` at 100 and 101.

Notes:
- 240p 1.10b is a plain DOL loaded at 0x80003100 with contiguous sections. It is the older build, which has a direct download; newer builds (1.19) are on [itch.io](https://artemiourbina.itch.io/240p-test-suite) and have no stable URL.
- Swiss's DOL is a compressed loader at 0x802C7EA0.
- devkitPro's gamecube-examples (NeHe GX lessons, acube, texturetest, triangle) were in an earlier bins commit and were removed: that repo states no license.
- Programs that read the pads show their idle state in ctest, except `hb_3D_Light1_ab` (A+B held from field 20: the red and green point lights orbit the torus) and `hb_3D_Light3_a` (A held: the shininess goes up to 90). With `--input` (see `src/gc/host/pad_in.h`) 3D_Light1 X/Y zoom, 3D_Light3 B lowers the shininess, and 3D_CubedTileDemo has its own controls.
- No sourced program uses fog. Fog through the whole pipeline is covered by nullGC's own hw-tests instead: `gx_raster_crc` (perspective fog, a frame CRC) and `gx_raster_pe` (linear fog, checked pixels). Display lists are drawn in `gx_vtx_fmt` (a quad from a list, checked pixels).
