# iplfont

Replacement fonts for the GameCube IPL ROM. The SDK (`OSInitFont`/`OSLoadFont`) and homebrew read a Windows-1252 font and a Shift-JIS font from the ROM over EXI, decompress them and draw text with them. nullGC has no ROM, so this tool renders both fonts from open-licensed fonts, and the EXI IPL device (`src/gc/exi/exi_ipl.cpp`) serves them at their ROM offsets. No Nintendo ROM data is used or needed.

```
pip install --require-hashes --only-binary :all: -r tools/iplfont/requirements.txt
python3 tools/iplfont/iplfont.py --fetch          # writes src/gc/exi/iplfont_{ansi,sjis}.bin
python3 tools/iplfont/iplfont.py --fetch --check  # CI: the committed blobs must match
python3 tools/iplfont/test_iplfont.py
```

`--fetch` downloads the pinned fonts into `~/.cache/nullgc-iplfont` (or `$NGC_IPLFONT_CACHE`, or `--cache dir`) and checks their sha256. The build turns the committed `.bin` files into C arrays (`cmake/bin2c.cmake`), so the emulator needs no external file. `nullGC --ipl-font-off` makes the font regions read 0 like the rest of the ROM.

## Source fonts

| Font | Version | File sha256 | License |
|---|---|---|---|
| DejaVu Sans (`DejaVuSans.ttf`, ANSI font, and the one Shift-JIS glyph Noto lacks) | 2.37, from [dejavu-fonts-ttf-2.37.tar.bz2](https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2) (archive sha256 `fa9ca4d1...e17d7`) | `7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954` | Bitstream Vera license + public domain DejaVu changes, `LICENSE.DejaVu` |
| Noto Sans JP Regular (`NotoSansJP-Regular.otf`, Shift-JIS font) | 2.004, [notofonts/noto-cjk tag Sans2.004](https://raw.githubusercontent.com/notofonts/noto-cjk/Sans2.004/Sans/SubsetOTF/JP/NotoSansJP-Regular.otf) | `dff723ba59d57d136764a04b9b2d03205544f7cd785a711442d6d2d085ac5073` | SIL OFL 1.1, `LICENSE.NotoSansJP` |

The generated blobs are bitmap renderings of these fonts and carry no font names. Their licenses, per blob:
- `src/gc/exi/iplfont_ansi.bin` is rendered from DejaVu Sans only: Bitstream Vera license (with the public domain DejaVu changes), `LICENSE.DejaVu`.
- `src/gc/exi/iplfont_sjis.bin` is rendered from Noto Sans JP: SIL OFL 1.1, `LICENSE.NotoSansJP`. It also holds one glyph from DejaVu Sans (U+2252, SJIS 0x81E0, which Noto lacks), under the Bitstream Vera license, `LICENSE.DejaVu`. The 32 box-drawing cells (SJIS 0x849F-0x84BE) are drawn by `iplfont.py`; only which arms each has, and how heavy, comes from Noto.

The C arrays the build makes from them (`gen/iplfont_*.cpp` in the build directory) and the nullGC binaries that embed them carry the same licenses for that data; the root `NOTICE` says so. `LICENSE.DejaVu` is the upstream file with its typographic quotes changed to ASCII ones.

## Determinism

The output depends on the FreeType, HarfBuzz and raqm versions, because the half and full width forms come from the OpenType `hwid`/`fwid` features. The Pillow 12.3.0 wheel bundles all three (FreeType 2.14.3), and `requirements.txt` pins it by hash for CPython 3.12 on x86-64 Linux, which is what CI uses. With another Pillow, `iplfont.py` still writes the files but warns, and `--check` refuses to run. The Yay0 encoder is deterministic.

## Format

These are the facts the SDK relies on, written down in our own words. Sources:
- YAGCD's IPL ROM map: the ROM size, the EXI read command, the two font regions.
- The SDK's `OSFontHeader` field layout, as published in the decompilation projects' headers.
- The SDK's font code (`OSFont.c`) as decompiled by the zeldaret/tp project, read for the behaviour the ROM fonts have to match: the 0x100-byte reads into the tail of the buffer, the `Yay` check, the 2-bit to I4 expansion through the 4 level bytes, the rounding of the image offset, the ANSI code - 0x20 mapping, the Shift-JIS glyph order (0x20C, 0x2BE, 188 cells per lead byte) and the `T` patch. These are interface facts used for interoperability. No code, tables or comments were copied from it: `iplfont.py` computes the Shift-JIS order from Python's `shift_jis` codec, and everything here is a description.

ROM. The IPL ROM is 2 MB, read over EXI channel 0 device 1 with a 32-bit command of `address << 6`. Two regions hold the fonts, each as one Yay0 stream from the region's first byte:

| ROM offset | Bytes read by the SDK | Font | Decoded size here |
|---|---|---|---|
| 0x1AFF00 | 0x4D000 | Shift-JIS | 0x90F00 |
| 0x1FCF00 | 0x3000 | Windows-1252 ("ANSI") | 0x10120 |

The SDK reads the whole region in 0x100-byte DMAs into the tail of the caller's font buffer (0x120 + 0x20000 bytes for ANSI, 0xF00 + 0x120000 for Shift-JIS), checks for the `Yay` magic, then decodes to the start of the buffer. The compressed stream therefore has to fit in its region, and the decoded data must end before the tail it is read into.

Yay0. Big-endian header: `Yay0`, the decoded size, the offset of the link stream and the offset of the chunk stream. The mask stream follows the header as 32-bit words, used most significant bit first. A 1 bit copies the next chunk byte. A 0 bit takes the next 16-bit link: the copy source is `(link & 0xFFF) + 1` bytes back, and the length is `(link >> 12) + 2`, or, when the top 4 bits are 0, the next chunk byte + 18. Decoding stops once the decoded size is reached. `yay0.py` is our own encoder (greedy with one-step lazy matching) and decoder.

Decoded font. A 0x30-byte big-endian header:

| Offset | Size | Field | ANSI | Shift-JIS |
|---|---|---|---|---|
| 0x00 | 2 | font type | 0 | 1 |
| 0x02 | 2 | first char | 0x20 | 0x8140 |
| 0x04 | 2 | last char | 0xFF | 0x9872 |
| 0x06 | 2 | invalid char | 0x20 | 0x8140 |
| 0x08 | 2 | ascent (baseline row) | 19 | 20 |
| 0x0A | 2 | descent | 5 | 4 |
| 0x0C | 2 | widest glyph | max of the width table | 24 |
| 0x0E | 2 | leading | 2 | 2 |
| 0x10 | 2 | cell width | 24 | 24 |
| 0x12 | 2 | cell height | 24 | 24 |
| 0x14 | 4 | bytes per sheet, as I4 | 0x20000 | 0x20000 |
| 0x18 | 2 | sheet format | 0 (GX I4) | 0 |
| 0x1A | 2 | cells per sheet row | 21 | 21 |
| 0x1C | 2 | cell rows per sheet | 21 | 21 |
| 0x1E | 2 | sheet width | 512 | 512 |
| 0x20 | 2 | sheet height | 512 | 512 |
| 0x22 | 2 | width table offset | 0x30 | 0x30 |
| 0x24 | 4 | sheet image offset | 0x120 | 0xF00 |
| 0x28 | 4 | all sheets, as I4 | 0x20000 | 0x120000 |
| 0x2C | 4 | I4 value of each 2-bit level | 00 55 AA FF | 00 55 AA FF |

The width table has one advance width in pixels per glyph. The sheets start at the sheet image offset (the SDK rounds it up to 32 when it expands them). In the ROM they use 2 bits a pixel, in the order an I4 texture uses 4 bits: 8x8-pixel tiles of 16 bytes, tiles left to right and then down the sheet, 2 bytes per tile row, and the leftmost pixel in the top 2 bits of a byte. `OSInitFont` expands this in place into a real I4 texture by mapping each 2-bit value through the 4 level bytes (high nibble for even pixels, low nibble for odd ones). Glyph `n` is in sheet `n / 441`, cell row `(n % 441) / 21`, cell column `n % 21`.

Glyph order. The header does not describe the mapping from characters to glyphs: the SDK hard-codes it, so the fonts have to follow it.
- ANSI: glyph = code - 0x20, for codes 0x20-0xFF (224 glyphs, one sheet). Codes that Windows-1252 leaves undefined, and 0x7F, are blank. 0xAD (soft hyphen) is drawn as a hyphen.
- Shift-JIS (3761 glyphs, 9 sheets):
  - 0x000-0x20B: the JIS X 0208 non-kanji (SJIS 0x8140-0x84BE), the assigned cells only, in code order.
  - 0x20C-0x26A: single-byte 0x20-0x7E, 12 pixels wide (0x5C is a yen sign, as in JIS X 0201; 0x7E is drawn as a tilde, because Noto has no half-width overline).
  - 0x26B-0x2A9: half-width katakana 0xA1-0xDF.
  - 0x2AA-0x2BD: unused, blank.
  - 0x2BE on: JIS level 1 kanji, 188 cells per lead byte from 0x8840 (trail bytes 0x40-0xFC, skipping 0x7F), up to 0x9872. The cells before 0x889F are blank.

  Codes in SJIS rows 0x85-0x87 make the SDK index glyphs from 0x20C onwards, which reach into the kanji. That comes from its own table, and the font cannot fix it. After loading, the SDK also overwrites the first 8 columns of rows 4-7 of the half-width `T` (a ROM glyph fix). Our `T` has its bar on row 4 and its stem around columns 5-6, so the change is small.

Rendering. Glyphs are rendered with Pillow at the cell size (DejaVu Sans 18 px on baseline row 19; Noto Sans JP 22 px on baseline row 20, full-width forms centred in 24 pixels, half-width forms in 12). Glyphs that would cross the cell edge are moved inside it; an ANSI glyph moved right gets an advance width that covers its ink. FreeType does not snap vertical stems to the pixel grid, so a thin stem can fall across 2 columns at half strength each. Where 4 or more rows have their whole ink run in the same 2 columns and neither is at full level, the ink moves into the darker column. Then the 8-bit coverage is rounded to 4 levels. The box-drawing cells are drawn as full-level 1-pixel (light) or 3-pixel (heavy) lines through column 11 and row 12, running to the cell edges so that neighbours join.

## Not verified

- The real fonts' header values (font type, ascent/descent, leading, invalid char) are not known from a public source. The values above are ours, and the SDK does not read the type, char range or invalid char fields.
- None of this has been run against SDK titles or on a console yet.
