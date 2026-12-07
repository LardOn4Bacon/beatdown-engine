# Beatdown mission map `.map`

Status: grid, tileset link, text and placement decoded, high confidence. The
object/unit block and two 1 KiB tables are only partly understood.
Decoder: `tools/mapfile.py` (needs `tools/cti.py`).

```
mapfile.py --dat BEATDOWN.DAT --map maps/M1.map --cti maps/la.cti --out DIR
```

The decoder also understands `.lmp` lighting when `--lmp` and `--lut` are
passed; see [lmp.md](lmp.md).

## Layout (little endian), loader `0x416db0`

Read strictly in this order. Any short read fails the load.

| # | size | field | goes to |
|---|---|---|---|
| 1 | u16 | version, 10 in all 22 maps (not checked by the loader) | |
| 2 | u16 | W, the used width in cells | `0x472cc8` |
| 3 | u16 | H, the used height in cells | `0x478898` |
| 4 | 200 x 200 x u16 | cell grid, row-major: index = `y*200 + x`. Value = tile definition index in the city `.cti` | `0x45d440` |
| 5 | 64 x 16 | block **R**: building rectangles, 4 x i32 (`x0`, `y0`, `x1`, `y1`) in cells, inclusive. An all-zero entry ends the list (0-50 used per map). Used to hide roofs (flag `0x04`) while a unit is inside | `0x472d08` |
| 6 | 64 x 16 | block **S**: 16-byte entries. The loader counts leading entries whose first i32 is > 0. Meaning not traced (**guess:** spawn or trigger zones) | `0x4533f8` |
| 7 | 216 x 164 | object/unit records (0x8a60 bytes). The engine overwrites two fields of each record at load (a timestamp at +0x3c and `0xdc` at +0xa1) | `0x49e920` |
| 8 | char[12] | tileset name, NUL padded: `LA.til`, `Chicago.til`, `NY.til` | `0x4788a0` |
| 9 | u8 n, n bytes | mission title | heap |
| 10 | u16 n, n bytes | briefing text, CRLF lines | heap |
| 11 | 52 bytes | mission settings. Byte 0x20 != 0 = night map: load the `.lmp` | `0x472cd0` |

Some maps have 2-55 extra bytes after block 11. The loader never reads them.
One map's extra bytes hold a fragment of briefing text, so they are leftover
editor buffer and can be ignored.

W x H is the play area. Cells outside it are not blank: they hold plain editor
fill (asphalt, empty ground, or def 1000), and in a few maps stray props. A
render of the whole 200x200 grid with the W x H box outlined shows the city
sitting inside the box and only flat fill outside. So a renderer should clip
to W x H. Def 1000 (flags `0x39`, flat) also appears inside play areas.

After loading, the game sets the scroll origin from H: `x = H*32`, `y = -(H*24)`.

## Screen placement (view builder `0x416480`, tile draw `0x41e6d0`)

- Diamond isometric, **64 x 48** px cells (diamond half-height 24).
- Cell `(x, y)` anchor: `sx = (x - y) * 32`, `sy = (x + y) * 24`. This is the
  top-left of the cell's 64x48 box.
- A layer's image goes with its top-left at `(sx + xoff, sy - yoff)`.
- World units: cell = position / 33 (`0x21`). Game positions are 33 sub-units
  per cell on both axes.

### Draw order

For pass in 0..5. Then for screen rows top to bottom (constant `x + y`, stepping
24 px). Then within a row, left to right (`x` ascending, `y` descending). Draw
every layer of the cell's def whose pass equals the current pass.

In pass 1 the builder first queues the units standing in the cell, then the map
object in that cell, then the cell's pass-1 layers. So a wall in the same cell
covers a unit standing in it. The queue holds 16-byte entries (pointer,
layer/mode, x, y). The queue for pass 4 (roofs) is counted separately so it can
be skipped as a group.

Clipping in `0x41e6d0` uses the view rectangle at `0x448d24` / `0x448d28` /
`0x448d2c`. The blitter is chosen by mode: 0 = plain A image (`0x409ca0`),
7 = plain B image, `0x20` = translucent through `gametr` (`0x40a9f0`),
anything else = lit through `gamelt` row = mode (`0x40a4e0`). See [lut.md](lut.md).

Cell flags that affect drawing and movement are documented in [cti.md](cti.md).

## How it was proven

- All 22 shipped maps parse with these sizes, and the strings land on readable
  mission titles and briefings.
- LA mission "Terminate Wannabes" (68x50): a fenced suburban block with houses,
  yards, sidewalks, street lamps, and a road grid with lane markings and
  crosswalks. Roofs, walls and fences join across cells with no seams or shear.
- Chicago warehouse district (122x132): warehouses with saw-tooth roofs, tank
  farms, rail yard tracks that run continuously across dozens of cells, and
  parked trucks.
- NY Central Park (80x118): park paths, trees and four brick blocks.
- Full-resolution crops of the LA and Chicago maps were inspected: sidewalk
  paving, kerbs and roof edges line up pixel-exact.

Proof images stay out of the repo.

## Open questions

1. The 164-byte object/unit records (block 7). Field +0x02 of the per-cell
   index grids at `0x4c00d8` / `0x4a7498` points into them. They need their own
   pass. That is the next format to crack for unit spawns.
2. Block S meaning.
3. The 52-byte settings block beyond byte 0x20 (bytes 0, 3, 4, 5 are 0/1 flags,
   and one map has `0x8d` at byte 7). **Guess:** allowed gangs / unit types /
   starting cash. The mission setup code would confirm it.
