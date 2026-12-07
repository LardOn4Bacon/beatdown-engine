# Beatdown resource container and RLE sprite frames

Status: decoded, high confidence for layout, pixels, frame sizes, slot names and direction order. Anything not confirmed is marked **guess**.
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

Entries are complete standard files: **39 BMPs** and **27 WAVs** (an earlier draft said 45 and 21; that was wrong). BMPs are 8-bit, uncompressed, bottom-up, rows padded to a multiple of 4 bytes. WAVs are PCM, mono or stereo. `datfile.py FILE OUTDIR` lists or extracts them. Known index uses from the exe:

| entry | what | loaded by |
|---|---|---|
| 18 | 640×480 loading screen (own palette), shown with a fade in | `0x408ead` |
| 20 | 640×480, game palette, palette flag set | `0x413bf0` |
| 23 | 640×480, game palette, palette flag set, kept in a global surface | `0x410d90` |
| 62 | 640×480 full-screen art, palette flag set | `0x409a40` (called with `0x3e`) |
| 63 | 348×95 message box backdrop, blue `(0, 0, 255)` colour key | `0x40ef50` (error box) |

Transparent colour in UI BMPs: pure blue (the BMP index whose colour is `(0, 0, 255)`), set as a DirectDraw colour key (`0xff0000` in `COLORREF` form) by `0x40fd20`.

### BMP details (reader `0x410020`)

- The reader reads 14 bytes (file header), 40 bytes (info header), `0x400` bytes (colour table), then `stride * height` pixel bytes in one go. **Pixels start right after the colour table. `bfOffBits` is never read.** In all 39 BMPs `bfOffBits` is 1078 (= 14 + 40 + 1024), so both readings give the same offset in his files.
- Header is always the 40-byte `BITMAPINFOHEADER`, 8 bpp, compression 0, `biClrUsed` 0, positive height (bottom-up). `stride = (width + 3) & ~3`. 18 of the 39 have a width that is not a multiple of 4, so padding matters.
- 12 BMPs (those with `biSizeImage` = 0: entries 0, 3, 5, 7, 8, 10, 11, 21, 23, 59, 62, 63) carry 2 extra bytes after the pixels. The reader ignores them.
- The reader copies the last file row first, so the surface is top-down in memory. A negative height is not handled (none exist).
- The BMP's own colour table only matters if the caller passes the palette flag; see [palette.md](palette.md).

## 2. RLE frame record (shared by `alforno.23`, `.csp` and `.cti`)

| offset | type | field |
|---|---|---|
| 0 | u16 | `n` = number of bytes that follow. **0 = empty slot (no frame)**; the blitter returns on a NULL frame |
| 2 | u16[H] | row offsets, one per row, relative to the first byte after this table |
| 2+2H | u8[] | row code streams |

Row code stream, read until the `0x00` byte:

| byte | meaning |
|---|---|
| 0x00 | end of row |
| 0x01-0x7f | `n` literal palette indices follow; copy them |
| 0x80\|n | skip `n` transparent pixels |

- **Opcode `0x80` is a valid skip of 0 pixels in the blitter** (`0x409ca0`: skip distance is `byte - 0x80`, so 0 just does nothing). **It never occurs in any shipped file.** I scanned every frame of `alforno.23` (14,272 frames, about 3.7 million codes), the three `.csp` files and all three `.cti` files: zero `0x80` codes. A decoder can treat it as skip 0 or as an error with the same result on this data.
- Every row of a frame sums to the same width W. A fully empty row is `0x80|W, 0x00`, and many empty rows share one stream through the offset table.
- **W and H are not stored in the record.** They come from the caller:

| source | W x H | where it comes from |
|---|---|---|
| `alforno.23` frames (sprite and outline layers) | **84 x 90** | constants in the unit draw `0x41f640` (descriptor height `0x5a`, right bound `0x54`). Every one of the 14,272 non-empty frames decodes to exactly 84 wide |
| `blood.csp`, `bloodspt.csp` | **84 x 90** | drawn through the same descriptor as units (`0x41f2b0`) |
| `molotov.csp` | **32 x 35** | constants in the effect draw `0x40b820`, case 1 (width bound `0x20`, height `0x23`) |
| `.cti` layers | **stored per layer**, 1..255 wide/high; real max 121 x 222 | u8 width and u8 height in each layer descriptor (section 5) |

So the engine does not need to search for H. `tools/sprites.py` still has `guess_height` as a cross-check; it agrees with the table on every file.
- **Max frame width:** 84 (alforno, blood, bloodspt), 32 (molotov), 121 (largest `.cti` layer: la.cti and ny.cti; chicago max is 93). Runs never cross a row and are at most 127 long, so a width above 127 would need two skip codes; none is needed.
- The blitter has clipped variants (left clip, right clip, top/bottom bounds in the descriptor at +8..+0xb) and lit/translucent variants at `0x40a090`, `0x40a4e0`, `0x40a9f0`, `0x40b080`. **Guess:** lit (`gamelt`), translucent (`gametr`), fill. Not needed to decode the pixels.

### Where a frame is drawn (anchors)

There is no hotspot field in any record. Draw position is computed per kind of object. All numbers below are screen pixels, top-left of the frame.

**Units (`alforno.23`, 84 x 90), draw `0x41f640`.** A unit has a position `(x, y)` in 33-per-cell sub-units (`+2` and `+4`, u16). Cell = `x / 33, y / 33`; `fx = x % 33`, `fy = y % 33`. The map renderer (`0x416480`) queues the unit at its cell with `(qx, qy)`, where `qx` is the cell's ground-diamond left edge on screen and `qy = diamond_top - tile.z` (z = byte at +2 of the cell's tile record, see section 5; 96 on flat ground). Then:

```
left = qx + (fx - fy) * 32/33 - 9
top  = qy + (fx + fy) * 24/33 + 39
```

(the constants `32/33 = 4 * 8/33`, `24/33 = 3 * 8/33`, 9 and -39 are in the exe's data at `0x42f0d0..0x42f0e0`). Blood, bloodspt, outline and the death composite are drawn with **the same top-left**.

- Foot anchor inside the frame: **(42, 70)** is the best reading. Evidence: the baked shadow's centre and the feet bottom out at rows 66-69 across all idle/walk frames; the exe's own selection box is `x 24..60, y 10..71` of the frame (centre x 42, bottom 71, rect built in `0x41f640`); the health bar is drawn at `x+22, y+68`. Confidence medium-high for the anchor as a picture point.
- **Placement rule: use the formula above as written.** It is the exe's own draw code (`0x41f640`). An independent engine render of M1 and m13 with it puts units on sidewalks and floors. Our earlier reference renders instead pinned frame pixel (42, 70) to the diamond point computed from world coordinates, which ignores the exe's -9/+39 terms and the tile height in `qy`; that was a guess and it floats units (about 33 px left and 109 px up of the exe placement in those renders). (42, 70) is still the right picture point for the selection box and health bar, not for placement.

**Tile layers (`.cti`), draw `0x41e6d0`.** `left = col_x + layer.x_off`, `top = row_y - layer.y_off`, where `(col_x, row_y)` is the top-left of the cell's ground diamond (the 64 x 48 ground image has x_off = y_off = 0). Row `r` of the screen grid has `row_y = -24 + 24 * r` (minus camera) and `col_x = 64 * column` (odd rows shifted left by 32). Proven by composing multi-layer tiles (poles, rails, lamp posts stand on their diamond).

**Effects.** `molotov.csp` (32 x 35): drawn at `(x - 16, y - 17)` for an object at screen point `(x, y)`, plus a first pass offset down by the object's height field (`+0x10`) that looks like a ground shadow (**guess**). Anchor = frame centre (16, 17). `blood.csp` is a hit overlay drawn on top of the unit at the unit's own top-left when the unit's hit flag (`+0x91`) is set; frame index = unit field `+0x8e`.

## 3. `alforno.23`: unit sprite banks

Container with 48 entries. Each entry is a **bank** of exactly 768 frame records back to back (the chain ends exactly at the entry size in all 48 banks).

```
record k = slot*128 + dir*16 + frame*2 + layer
  slot  0..5   action (names below)
  dir   0..7   facing
  frame 0..7   animation frame
  layer 0 = sprite, 1 = outline of the same pose
```

The loader at `0x4225e0` keeps two pointer arrays per bank, `sprites[6][8][8]` and `outlines[6][8][8]`, `0xc00` bytes per bank, empty records stored as NULL. Frame lookup in the draw code (`0x41f2b0`) is `sprites[slot][dir][frame]` using unit fields `+0x8d` (dir) and `+0x8f` (frame). **8 directions x 8 frames is confirmed** by the exe (frame counter wraps at 8, facing is 0..7) and by the data (every populated slot has all 64 sprite frames).

### Action slots (confirmed by the state to slot map at `0x41f0f0` and by looking at the frames)

| slot | name | when the exe uses it | what the frames show |
|---|---|---|---|
| 0 | idle | unit state 0 | standing, small fidget cycle |
| 1 | walk | states 1, 2 (moving) when the run flag (unit `+0x2d`) is 0 | legs moving; looks like a hunched walk in gang banks |
| 2 | attack | states 3, 4; frame is set by the combat code, not by a timer | gun raised, muzzle flash on frames 1, 3, 5 (bank 0) |
| 3 | walk_alt (run) | states 1, 2 when the run flag is set | present only in neutral banks 41-45 and 46; **empty in all 40 gang banks** |
| 4 | death | state 0x16 | falling and lying down; frame 7 is the final pose |
| 5 | (none in file) | states 0x17 and 0x18 | **empty in every bank.** The exe does not read the file slot: it draws a `bloodspt.csp` frame under the last death frame (slot 4 frame 7) at the same direction |

State 0x17 plays `bloodspt[dir*8 + frame]` then the body; state 0x18 (corpse staying) draws `bloodspt[dir*8 + 7]` with a translucent blit (`0x40a9f0`) plus the body.

### Direction order (confirmed)

`0x41ece0(x1, y1, x2, y2)` returns the facing from point 1 toward point 2 in map coordinates; callers pass (unit position, target cell centre) (see `0x40ccb0`). Map axes: +x goes down-right on screen, +y goes down-left.

| dir | map delta | on screen | |
|---|---|---|---|
| 0 | +x | down-right | |
| 1 | +x +y | down (toward camera) | |
| 2 | +y | down-left | |
| 3 | -x +y | left | |
| 4 | -x | up-left | |
| 5 | -x -y | up (away from camera) | |
| 6 | -y | up-right | |
| 7 | +x -y | right | |

Turn sense: increasing index is clockwise on screen. Checked against the art: dir 1 shows the chest and face (towards camera), dir 5 shows the back, dir 3 and dir 7 are left and right profiles with the pistol pointing the right way in slot 2. When `x1 == x2` and `y1 == y2` the function returns 6.

### Timing (per-unit-type table at VA `0x433d50`, file offset `0x32550`, confirmed from `0x41f0f0` and `0x40ccb0`)

Addresses in these specs are virtual addresses (image base `0x400000`). To find one in `beatdown.exe`: file offset = VA - `0x400000` - section RVA + section raw pointer. For `.data` (RVA `0x32000`, raw `0x30800`) that is VA - `0x401800`; for `.text` (RVA `0x1000`, raw `0x400`) it is VA - `0x400C00`; for `.rdata` (RVA `0x2f000`, raw `0x2e200`) it is VA - `0x400E00`.

18 rows x 26 bytes = 13 little endian u16 per row, indexed by unit type (unit `+0x8c`, 0..17). Frame advance rule: when `now - last_frame_tick > period`, frame += 1; wrap after 7. The clock is the game's millisecond timer, so periods are strict "greater than" and are rounded up to the render tick.

| word | meaning | confidence |
|---|---|---|
| 0 | think_ms, 50-120: think period; the attack logic runs once per period and the attack animation advances one frame per period | high, see [../rules/units.md](../rules/units.md) |
| 1 | slot 1 (walk) frame period, ms | high |
| 2 | slot 3 (run) frame period, ms | high |
| 3 | slot 0 (idle) frame period, ms | high |
| 4 | ms per cell step, walking | high (`+0x28` deadline in the move code) |
| 5 | ms per cell step when the run flag is set | high |
| 6 | idle_pause_ms (20000, 12000, 10000 or 1): when the cycle wraps to frame 0 the idle timer is set to `now - rand()` (0-32767), so the wait before the next cycle is `max(0, idle_pause - r)` | high, see [../rules/units.md](../rules/units.md) |
| 7-12 | not animation: attack class, defense, attack, max hp, cash cap (names and values in [../rules/units.md](../rules/units.md)) | - |

Per-type values (ms): walk frame 57-72 (typically 62-63), idle frame 80 (90 for types 1 and 6), step 270-660. Slot 2 (attack) is driven by the think period (word 0): 8 frames, each lasting `think_ms`. Slot 4 death (state 0x16) advances at more than 33 ms per frame; 0x17 and 0x18 blood-pool timing is in [../rules/units.md](../rules/units.md). Idle frame period 80 x 8 = 640 ms per fidget cycle.

Unit type to bank: gang units use `bank = unit_type` inside the gang's table (red, yellow, blue, green; types 0-9); neutral types 10-17 use the first table's index 10-17 (`alforno.23` banks 40-47). That mapping is from the loader and draw code. Type names (O.G., The Don, Queen B, Illinator, Cappa, Shorty, Shredda, Thug, Pipeguy, Gunman) are matched in [../rules/units.md](../rules/units.md).

Bank order: banks 0-9, 10-19, 20-29 and 30-39 are the same 10 unit types in four gang colour schemes (red, yellow, blue, green). The loader puts each group of 10 in its own table (`0x4897f8`, `0x497118`, `0x4b10d8`, `0x4b88d8`). Banks 40-47 are 8 neutral characters.

- **Outline layer:** a 1-pixel ring in index 111 `(244, 4, 4)` that traces the sprite's silhouette, shadow included. When the draw descriptor flag byte is `0x10` the exe draws `outline[type][slot][dir][frame]` from the red gang's table (`0x489df8`) in place of the sprite, for slots 0-3. **Guess:** selection/highlight.
- **Shadow:** baked into the sprite as near-black indices, mostly 138 `(8, 8, 8)`.

Slot occupancy per bank (S = 64 sprites, O = 64 outlines, - = all 128 records empty):

| banks | slot 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| 0-9 (red) | S+O | S+O | S+O | - | S | - |
| 10-39 (yellow, blue, green) | S | S | S | - | S | - |
| 40 | S | - | - | - | S | - |
| 41, 42, 43, 46 | S | S | S | S | S | - |
| 44 | S+O | S+O | - | S | S | - |
| 45 | S | S | - | S | S | - |
| 47 | S | - | - | - | - | - |

14,272 non-empty frames in total. Banks with an empty slot that the exe would select (for example run in a gang bank) simply draw nothing, because the blitter returns on NULL.

## 4. `.csp` effect sprites (`res/blood.csp`, `res/bloodspt.csp`, `res/molotov.csp`)

| offset | type | field |
|---|---|---|
| 0 | u16 | records per group (8 in all three files) |
| 2 | ... | frame records (section 2) back to back to end of file |

The loader at `0x4111e0` takes (destination array, path, total). Behaviour, read from the code:

- It reads the u16 `G`, then loops: read `G` records (u16 size + payload each) into consecutive slots, then stop if the stored count is at least `total`. The totals are hard-coded by the caller `0x408ead`: blood 8, bloodspt 64, molotov 64. The total is **not** in the file.
- **Group size 0 cannot happen in these files** (all three have 8). The loop body is a do-while, so `G = 0` would behave like `G = 1`.
- **Record counts that are not a multiple of `G`:** the total is only tested after a whole group. If `total` is not a multiple of `G` the exe stores a few extra records past the end of its array. If the file runs out before `total` is reached, the read at EOF succeeds with zero bytes, a NULL is stored, the stored count does not advance, and the loop never ends (a hang). Shipped files are exact: 8, 64 and 64 records, all multiples of 8, no zero-length records. A decoder should just read records to end of file.
- A zero-length record would count as stored, with a zero-byte buffer, and would crash the blitter. None exist.

| file | frames | size | use |
|---|---|---|---|
| blood.csp | 8 | 84 x 90 | hit overlay on a unit, frame = unit `+0x8e` |
| bloodspt.csp | 64 | 84 x 90 | index `dir*8 + frame`: blood pool under a dying/dead unit |
| molotov.csp | 64 | 32 x 35 | index `variant*8 + frame` (the exe uses unit/effect fields `+0x11`, `+0x25`): burning bottle |

So the header u16 is simply frames per direction (or variant): 8.

## 5. `.cti` city tilesets (`maps/chicago.cti`, `la.cti`, `ny.cti`) - layout of the file

Loader `0x41e510`. Fully parsed: the three files end exactly at the last record (no trailing bytes), every layer's stored W x H matches what the RLE rows decode to, every image index is in range and every image is used. The full tile-flag meanings are in [cti.md](cti.md); this is what the sprite viewer needs.

| offset | type | field |
|---|---|---|
| 0x0000 | 1024 x 56 bytes | tile records (`0xe000` bytes) |
| 0xe000 | u16 | image count `N` (501 chicago, 565 la, 379 ny; the exe rejects more than 600) |
| next | N x (u16 size, bytes) | image set A: normal images |
| next | N x (u16 size, bytes) | image set B: dark copy of each A image |

Tile record (56 bytes):

| offset | type | field |
|---|---|---|
| 0 | u8 | layer count 0..5 (0 = unused tile) |
| 1 | u8 | 0 on disk, the renderer uses it as a scratch flag |
| 2 | u8 | unit height offset: units standing in the cell are drawn this many px higher. 96 on most flat ground, 90 on a few, 60-115 and 185 on raised or lowered tiles. Not an image height |
| 3 | u8 | 0 |
| 4 | u16 | tile flags, see [cti.md](cti.md) |
| 6 | 5 x 10 bytes | layer descriptors (first `count` are valid) |

Layer descriptor (10 bytes): `u16 image index`, `i16 y_off` (pixels up), `i16 x_off`, `u8 width`, `u8 height`, `u8 pass` (observed 0, 1, 4; draw order group, units are inserted after pass 1), `u8 mode` (light mode: 0 = shade by `.lmp`, 1 = always full bright, 2 = draw the B image, 3 = skip when the map is lit; see [cti.md](cti.md)).

- Ground images are 64 x 48 with x_off = y_off = 0. The diamond is exactly 64 wide and 48 tall (checked on pixels). Other layers (poles, walls, buildings) range up to 121 x 222.
- **Image set B is set A remapped through `gamelt.lut` row 8**, exact for every pixel of all 1,445 images in the three cities, with the same transparency masks. B is a pre-darkened copy; an engine can build it at load time. See [cti.md](cti.md) and [lut.md](lut.md).
- Palette: the game palette (see [palette.md](palette.md)). Proof: composites of multi-layer tiles in all three cities render with natural colours.

## How it was proven

- The container index is self-consistent (sizes and offsets tile the file exactly), the BMP/WAV magics sit at every offset (39 + 27 = 66), and all 39 BMPs render correctly as a contact sheet of recognizable UI screens, portraits, and full-screen art.
- The RLE codec gives equal-width rows for every one of the 14,272 non-empty alforno frames (all 84 wide, H 90) and all `.csp` frames (84x90, 84x90, 32x35, matching the exe constants). The record chain ends exactly at each blob's end.
- Slot and direction names: rendered bank 0 (red) slots 0, 1, 2 for all 8 directions and slots 0-4 for one direction; dir 1 faces the camera, dir 5 faces away, slot 2 aims a pistol the correct way in profile. Neutral bank 41 has slot 3.
- Anchor: formula transcribed from `0x41f640`, constants read from the exe; feet and shadow measured over all slot 0-4 frames.
- `.cti`: parsed all three files with zero leftover bytes; composed multi-layer tiles and they stand on their ground diamonds with the right colours.

## Open questions

1. Settled: unit placement follows the exe formula (section 2, units).
2. The `.cti` `pass` byte (draw order group) is only partly understood.
3. Unit type names, and the combat timing of slot 2.
4. Blitter modes: which one uses `gamelt` / `gametr`, and how the outline is coloured.
