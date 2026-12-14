# Homebrew sources

`fetch.sh` downloads these into `files/` (gitignored). The binaries are never committed. Each download is checked against a pinned sha256.

| File | Upstream | License | Source code |
|---|---|---|---|
| `240pSuite-1.10b.dol` | [GameCube-240pSuite-1.10b.zip](https://sourceforge.net/projects/testsuite240p/files/OldFiles/Gamecube/) (SourceForge, Artemio Urbina) | GPLv2 (SourceForge project page, [WiiBrew](https://www.wiibrew.org/wiki/240p_Test_Suite)) | [ArtemioUrbina/240pTestSuite](https://github.com/ArtemioUrbina/240pTestSuite) |
| `swiss_r2174.dol` | [swiss_r2174.tar.xz](https://github.com/emukidid/swiss-gc/releases/tag/v0.7.0) (emukidid/swiss-gc v0.7.0) | GPL-2.0; bundled libraries' licenses are in the tarball's `Licenses/` | [emukidid/swiss-gc](https://github.com/emukidid/swiss-gc) at tag v0.7.0 |
| `gamecube-examples/` | [devkitPro/gamecube-examples](https://github.com/devkitPro/gamecube-examples) | no license file | built locally by `fetch.sh` only when `DEVKITPPC` is set; no binaries are fetched |

Notes:
- 240p 1.10b is a plain DOL loaded at 0x80003100 with contiguous sections. It is the older 2018 build, which has a direct download; newer builds (1.19) are on [itch.io](https://artemiourbina.itch.io/240p-test-suite) and have no stable URL. GitHub's license detector shows NOASSERTION for its repo; the project pages say GPLv2.
- Swiss's DOL is a compressed loader at 0x802C7EA0. To run it, LoadDol has to parse the DOL header.
- Other GPL GameCube projects (gekkoboot, ac-exploit-gc) release no plain DOL, only IPL/GCI/UF2 images, so they are left out.
- Using GPL binaries as emulator test inputs is fine. If they are ever redistributed, the source offer has to go with them.
