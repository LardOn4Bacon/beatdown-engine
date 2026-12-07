# Beatdown resource container and RLE sprite frames

Status: decoded, high confidence for layout and pixels. Slot names and direction order are guesses.
Decoders: `tools/datfile.py` (container), `tools/sprites.py` (frames, banks, `.csp`).

```
datfile.py FILE [OUTDIR]
datfile.py --sheet FILE out.png
sprites.py --dat BEATDOWN.DAT --alforno alforno.23 --out DIR [--csp blood.csp ...]
```

## 1. Container (`BEATDOWN.DAT`, `res/alforno.23`)

Little endian. Fixed 1032-byte header, then the entry blobs.

| offset | type | field |
|---|---|---|
| 0x000 | u32 | header size = `0x408` (1032). This also serves as the magic (`08 04 00 00`) |
| 0x004 | u32 | entry count (66 in `BEATDOWN.DAT`, 48 in `alforno.23`; max 128) |
| 0x008 | u32[128] | entry size in bytes; unused slots are 0 |
| 0x208 | u32[128] | absolute file offset of the entry; unused slots are 0 |
| 0x408 | ... | entry data, packed back to back in index order (entry 0 at `0x408`) |

Checks: the sizes sum to file size − 1032 for both files, and each offset equals the previous offset + size.

The exe reads exactly `0x408` bytes, checks the byte count, then seeks to `offset[i]`. There is no name table, so entries are addressed by index only.

### `BEATDOWN.DAT` contents

Entries are complete standard files: **45 BMPs** (8-bit, uncompressed, bottom-up rows, stride padded to 4) and **21 WAVs** (PCM 16-bit, 11/16/22/44 kHz, mono or stereo). `datfile.py FILE OUTDIR` lists or extracts them. Known index uses from the exe:

| entry | what | loaded by |
|---|---|---|
| 18 | 640×480 loading screen (own palette), shown with a fade in | `0x408ead` |
| 20 | 640×480, game palette, palette flag set | `0x413bf0` |
| 23 | 640×480, game palette, palette flag set, kept in a global surface | `0x410d90` |
| 62 | 640×480 full-screen art, palette flag set | `0x409a40` (called with `0x3e`) |
| 63 | 348×95 message box backdrop, blue `(0, 0, 255)` colour key | `0x40ef50` (error box) |

Transparent colour in UI BMPs: pure blue (the BMP index whose colour is `(0, 0, 255)`), set as a DirectDraw colour key (`0xff0000` in `COLORREF` form) by `0x40fd20`.

## 2. RLE frame record (shared by `alforno.23` banks and `.csp` files)

| offset | type | field |
|---|---|---|
| 0 | u16 | `n` = number of bytes that follow. **0 = empty slot (no frame)** |
| 2 | u16[H] | row offsets, one per row, relative to the first byte after this table |
| 2+2H | u8[] | row code streams |

Row code stream, read until the `0x00` byte:

| byte | meaning |
|---|---|
| 0x00 | end of row |
| 0x01-0x7f | `n` literal palette indices follow; copy them |
| 0x81-0xff | skip `n & 0x7f` transparent pixels |

- Every row of a frame sums to the same width W. A fully empty row is `0x80|W, 0x00`, and many empty rows share one stream through the offset table.
- **W and H are not stored in the record.** The drawing code gets H from its caller (sprite descriptor field +6). Observed sizes are 84×90 for `alforno.23` and `blood` / `bloodspt.csp`, and 32×35 for `molotov.csp`. `tools/sprites.py` recovers H as the smallest H > 1 for which every row decodes to the same width. That is unique on every frame in all four files.
- There is no hotspot field in the record. The anchor point must be fixed per sprite type in code. **Guess:** bottom-centre of the 84×90 cell, since units' feet sit near y ≈ 80 and x ≈ 42. To confirm, find the x/y adjustments in the callers of the blitter (`0x40b820`, `0x41e6d0`, `0x41f2b0`).
- Runs never cross a row and are at most 127 long (widths above 127 would need two skip codes).

Confirmed by the blitter at `0x409ca0`. It takes a descriptor (frame pointer, surface index, H at +6, first/last row at +8 / +0xa) and a mode word. Per row it looks up the u16 offset, then copies or skips exactly as in the table above. Four more variants with the same row walk exist at `0x40a090`, `0x40a4e0`, `0x40a9f0` and `0x40b080`. **Guess:** these are the clipped, lit (`gamelt`), translucent (`gametr`) and outline/colour-fill draws. That is not confirmed.

## 3. `alforno.23`: unit sprite banks

Container with 48 entries. Each entry is a **bank** of exactly 768 frame records back to back (the chain ends exactly at the entry size in all 48 banks).

Bank layout, matching the loader loop at `0x4225e0` (6 × 8 × 8, two reads per step):

```
record k = slot*128 + a*16 + b*2 + layer
  slot  0..5   action / animation
  a     0..7   direction (rows in the contact sheets)
  b     0..7   animation frame (columns; plays as a smooth cycle)
  layer 0 = sprite, 1 = outline of the same pose
```

In memory the loader keeps two pointer arrays per bank, `sprites[6][8][8]` and `outlines[6][8][8]`, `0xc00` bytes per bank. That means 768 pointers, with empty records stored as NULL.

- **Outline layer:** a 1-pixel ring in index 111 `(244, 4, 4)` that traces the sprite's silhouette, shadow included. Proven by drawing the outline over the sprite: it sits exactly on the edge. **Guess:** it is the selection or occluded-unit highlight, recoloured at draw time.
- **Shadow:** baked into the sprite as near-black indices, mostly 138 `(8, 8, 8)`. **Guess:** the game draws it as is. It might instead remap it through `gametr`, which would need confirming in the blitter mode.
- Slot usage differs by bank (see the table below). The meaning of slots 0-3 (walk / attack / idle / ...?) is a **guess**. Slot 4 is the death fall in every bank that has one (bank 0 proof: it ends lying down). Slot 5 is empty everywhere. Matching against the game's unit-state code would confirm the names.
- **Direction order** is a guess too. Rows 0 and 4 face opposite ways, so it goes round the compass, but the start direction and turn sense still need a check. The movement code's direction-from-delta table would confirm them.

Bank order (from the contact sheet and loader): banks 0-9, 10-19, 20-29 and 30-39 are the same 10 unit types in four gang colour schemes (red, yellow, blue, green). The loader puts each group of 10 in its own table (`0x4897f8`, `0x497118`, `0x4b10d8`, `0x4b88d8`). Banks 40-47 are 8 neutral characters (cops, civilians...). They go into the first table after the red gang, at index 10..17. Matching the unit types to names (thug, pipeguy, gunman, shorty, hooker, chemist, cop, ped, from the manual portraits) is a **guess** for now.

Slot occupancy per bank (S = 64 sprites, O = 64 outlines, − = all 128 records empty):

| banks | slot 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| 0-9 (red) | S+O | S+O | S+O | − | S | − |
| 10-39 (yellow, blue, green) | S | S | S | − | S | − |
| 40 | S | − | − | − | S | − |
| 41, 42, 43, 46 | S | S | S | S | S | − |
| 44 | S+O | S+O | − | S | S | − |
| 45 | S | S | − | S | S | − |
| 47 | S | − | − | − | − | − |

14,272 non-empty frames in total. Only the red gang and bank 44 carry outlines. **Guess:** red is the player's gang in single player, and the outline is the "unit hidden behind a building" silhouette. Checking the draw call that uses the outline table would confirm it.

## 4. `.csp` effect sprites (`res/blood.csp`, `res/bloodspt.csp`, `res/molotov.csp`)

| offset | type | field |
|---|---|---|
| 0 | u16 | records per group (8 in all three files) |
| 2 | ... | frame records (section 2) back to back to end of file |

The loader at `0x4111e0` gets (destination array, path, total). It reads the u16, then reads groups of that many records until `total` non-empty frames are stored. The totals are hard-coded by the caller `0x408ead`: blood 8, bloodspt 64, molotov 64. So the u16 is the frames per direction (or per variant), and the total is not in the file.

| file | frames | size | looks like |
|---|---|---|---|
| blood.csp | 8 | 84×90 | one blood spray, 8 frames |
| bloodspt.csp | 64 | 84×90 | 8 variants × 8 frames, a pool growing |
| molotov.csp | 64 | 32×35 | 8 × 8 burning bottle tumbling |

## How it was proven

- The container index is self-consistent (sizes and offsets tile the file exactly), the BMP/WAV magics sit at every offset, and all 45 BMPs render correctly as a contact sheet of recognizable UI screens, portraits, and full-screen art.
- The RLE codec gives equal-width rows for every one of the 14,272 non-empty alforno frames and all `.csp` frames. The record chain ends exactly at each blob's end.
- A contact sheet of all 48 banks (one pose per direction) shows clean characters with no shearing, correct gang colours once the game palette is applied, and four matching unit typelines plus a set of neutrals.
- Coherent 8-frame animation cycles: a gun-raise (bank 0, slot 0, one direction) and a death fall that ends lying down (bank 0, slot 4). Outlines sit exactly on their sprite when overlaid.
- The exe loader and blitter structure (addresses above) match the layout.

## Open questions

1. Where H (90 / 35) and the anchor point come from in code. They are probably per-sprite-type constants in the blitter callers.
2. Slot meanings, direction order, and the unit-type / bank names.
3. Blitter modes: which one uses `gamelt` / `gametr`, and how the outline is coloured per team or selection.
4. The meaning of the `.csp` header u16 (frames per group is the loader behaviour; "8 directions" vs "8 variants" is a guess).
