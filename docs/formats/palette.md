# Beatdown palette

Status: decoded, high confidence. Decoder: `tools/palette.py`.

## Where it lives

There is no standalone `.pal` / `.act` / `.col` file. The game palette bytes do not appear in `beatdown.exe` in any form (RGBQUAD, RGB, BGR, or 6-bit).

The game palette is the colour table of 8-bit BMP files stored inside `BEATDOWN.DAT` (container layout: see [sprite-container.md](sprite-container.md)).

The exe has one BMP reader (`0x410020`). It takes a palette flag (4th argument). When the flag is set it builds a DirectDraw palette from the BMP's colour table and attaches it to the primary surface. **When the flag is 0 the BMP's own colour table is ignored** and its pixels are shown with whatever palette is active. So "the palette" is whatever the last BMP loaded with that flag carried. Callers that pass the flag include `0x4029e4`, `0x407550`, `0x409a40`, `0x410d90`, `0x413bf0`.

Seven distinct colour tables exist among the 39 BMPs in `BEATDOWN.DAT` (the 27 WAV entries have none):

| md5 prefix of the 1024-byte table | entries | role |
|---|---|---|
| 64ea3579 | 4, 10, 11, 12, 13, 14, 15, 19, 20, 23, 49, 50, 51, 52, 53 | **game palette**: sprites, LUTs and in-game screens use it |
| e45be7b3 | 0, 1, 2, 3, 5-9, 21, 54-57, 59, 60, 63 | Windows-style front-end palette (first entries are the 16 Windows system colours) |
| 0b924de9 | 16, 17, 61 | full-screen art |
| 1c92e65a | 18 | loading screen (loaded with the palette flag by `0x408ead`) |
| 42ea5849 | 62 | full-screen art (loaded with the palette flag by `0x409a40`, arg `0x3e`) |
| 9fc71904 | 64 | full-screen art |
| 4fa0dc99 | 65 | full-screen art |

Entries 20 and 23 are loaded with the palette flag by `0x413bf0` and `0x410d90`. Both carry the game palette.

`tools/palette.py` reads entry 4 by default:

```
palette.py BEATDOWN.DAT [out.png]
```

## Which palette goes with which file

| data | palette | confidence |
|---|---|---|
| `BEATDOWN.DAT` BMPs 4, 10-15, 19, 20, 23, 49-53 | the game palette `64ea3579` (they carry it) | high |
| `BEATDOWN.DAT` BMPs 0-3, 5-9, 21, 54-57, 59, 60, 63 | own table `e45be7b3` (front-end / Windows-style) | high that the tables differ; whether each is installed or drawn under another palette depends on the flag, see above |
| `BEATDOWN.DAT` BMPs 16, 17, 61 / 18 / 62 / 64 / 65 | their own tables (`0b924de9`, `1c92e65a`, `42ea5849`, `9fc71904`, `4fa0dc99`): full-screen art, loading screen, intro-like screens | high for the tables |
| `res/alforno.23` sprites | no palette inside; the game palette | high |
| `res/*.csp` | no palette inside; the game palette | high (blood reds come out right) |
| `maps/*.cti` | no palette inside; the game palette (same for chicago, la and ny) | high: composed tiles from all three render with natural colours; closes the earlier open question |
| `gamelt.lut`, `gametr.lut` | built against the game palette | high for gamelt, see below |

Every sprite/tile frame stores raw palette indices and nothing else, so one 256-entry table colours all of them. Index 0 is black but is **not** the transparent colour in RLE frames: transparency is carried by the skip codes, not an index.

## BMP pixel data (reader `0x410020`)

- Pixels start right after the 1024-byte colour table. The reader reads the 14-byte file header, the 40-byte info header and the colour table, then `stride * height` pixel bytes. **It never reads `bfOffBits`.** In all 39 BMPs `bfOffBits` is 1078 (= 14 + 40 + 1024), so using `bfOffBits` or the end of the colour table gives the same offset in his files.
- All are 8 bpp, uncompressed, `biSize` 40, positive height (bottom-up rows). `stride = (width + 3) & ~3`; 18 of the 39 have a width that is not a multiple of 4, so row padding matters.
- 12 BMPs (entries 0, 3, 5, 7, 8, 10, 11, 21, 23, 59, 62, 63) have 2 extra bytes after the pixels. The reader ignores them.

## Byte layout (standard Windows BMP colour table)

The table starts at file offset `14 + biSize` (= 54 for every BMP here). It holds 256 entries (`biClrUsed` = 0 means 256), 4 bytes each:

| byte | meaning |
|---|---|
| 0 | blue |
| 1 | green |
| 2 | red |
| 3 | reserved (0) |

- Channel order in the file is B, G, R. The exe swaps bytes 0 and 2 to get a DirectDraw `PALETTEENTRY` (R, G, B, flags) before `CreatePalette`.
- The scale is **8-bit (0-255)**, not VGA 6-bit. Values like `0xf4`, `0xe8` and `0xff` occur, and nothing is shifted.
- Index 0 is `(0, 0, 0)` and index 255 is `(255, 255, 255)`.
- `CreatePalette` flags are `8BIT | ALLOW256`, so all 256 entries are used and none are reserved for Windows.

## How it was proven

1. **Light table fit.** `gamelt.lut` is 16 rows × 256 bytes. Row 0 is identity. Row `r` (1..9) matches `nearest_colour(palette[i] * (1 - r/10))` for 93-99% of indices with the `64ea3579` palette, and for under 8% with every other table in the archive. The LUT was built against this palette.
2. **Sprite colours.** Blood effects (`res/blood*.csp`) use indices `0x17` and `0x6f`. These come out `(168, 8, 8)` and `(244, 4, 4)`, i.e. red, only with this palette. The `alforno.23` gang sheets render as four clean colour schemes (red, yellow, blue, green) plus civilians/cops, with no shearing and recognizable characters.
3. **Exe behaviour.** The BMP reader at `0x410020` reads the 14-byte file header, the 40-byte info header, then exactly `0x400` palette bytes, and swaps R/B when its palette flag is set.

## Related tables (not palettes, built from it)

- `gamelt.lut` (4096 B), loaded by `0x40bf00` to `0x447cf0`. 16 × 256 remap. Row `r` = brightness `(10-r)/10` for `r` = 0..9. Rows 10-15 are all zero (unused, or "black"). **Guess:** `.lmp` cell values (2..8 seen) index these rows. A lit-map render would confirm it.
- `gametr.lut` (65536 B), loaded by `0x40bea0` to `0x437cf0`. 256 × 256 remap `tr[a][b]`. It is a colour blend table, but a plain 50/50 mean only gets 19% exact nearest-colour matches and 25/75 gets 41%. The true weighting or metric is **unconfirmed**. Finding the blitter that reads `0x437cf0` and which operand is source would confirm it.

## Palette fades (behaviour, for the engine)

- `0x40bf60` fade out: 128 steps. Each step subtracts 2 from every R, G, B that is >= 2, then writes the palette.
- `0x40bfe0` fade in: zero the palette, then ramp each channel toward the target with a float scale per step. The exact step count is not written down yet.

## Open questions

- The exact blend formula of `gametr.lut` (see above).
- Whether any mission or city swaps to a different palette. The three `.cti` tilesets all look right with the game palette and all in-game BMP entries share one table, so the answer is almost certainly no.
