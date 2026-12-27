# Beatdown city tileset `.cti`

Status: decoded, high confidence. Decoder: `tools/cti.py`.

Files: `maps/chicago.cti` (501 images, 769 defs in use), `maps/la.cti` (565, 884),
`maps/ny.cti` (379, 519). A map names its tileset as `LA.til` / `Chicago.til` / `NY.til`.
The game drops the 4-character extension and adds `.cti` (`0x4104d0`). After a
successful load it also creates a 400x400 surface (guess: minimap).

```
cti.py --dat BEATDOWN.DAT --cti maps/la.cti --out DIR
```

## Layout (little endian), loader `0x41e510`

| offset | size | field |
|---|---|---|
| 0x0000 | 1024 x 56 | tile definitions, read as one 0xe000-byte block into `0x47a538` |
| 0xe000 | u16 | `n` image count. The loader rejects `n > 600` |
| 0xe002 | n x (u16 len, len bytes) | image set **A**, pointers kept at `0x488538` |
| ... | n x (u16 len, len bytes) | image set **B**, pointers kept at `0x488e98` |

The chain ends exactly at end of file for all three cities.

Each image body is the shared RLE frame record ([sprite-container.md](sprite-container.md)
section 2): a u16 row-offset table, then row code streams. Width and height are
not stored. The tile definition layer that uses an image carries its width and
height. Every image is referenced by at least one def (checked, all three cities),
and the row-consistency height search agrees with the def sizes.

### Image set B

`B[i]` is `A[i]` with every pixel remapped through `gamelt.lut` row 8. This holds
for every pixel of every image in all three files (1,445 images checked, same
transparency masks). So B is a pre-darkened copy. An engine can build it at load
time instead of storing it. See [lut.md](lut.md).

## Tile definition (56 bytes)

| off | type | field |
|---|---|---|
| 0 | u8 | layer count, 0..5. 0 = unused slot |
| 1 | u8 | runtime marker. 0 in the file. The view builder `0x416480` clears it on the cell's own def and sets it to 1 on def id+1 when the cell is drawn with its alternate def. The sight tracer `0x420a60` reads it on the cell's own def (see [../rules/pathing.md](../rules/pathing.md) section 1) |
| 2 | u8 | object/unit y lift. A unit or object in this cell is placed this many px above the row's y (values 0, 60-115, 185). **Guess:** it is the anchor offset that puts an 84x90 sprite's feet on the diamond. The unit draw path would confirm it |
| 3 | u8 | 0 |
| 4 | u16 | flags (below) |
| 6 | 5 x 10 | layers |

Layer (10 bytes):

| off | type | field |
|---|---|---|
| 0 | u16 | image index (into A, or into B when light mode is 2 and the map is lit) |
| 2 | i16 | yoff: the image's top edge sits this many px above the cell anchor |
| 4 | i16 | xoff: px right of the cell anchor |
| 6 | u8 | width |
| 7 | u8 | height |
| 8 | u8 | draw pass 0..5. Only 0 (ground), 1 (walls, props, objects) and 4 (roofs / overhead) occur. Layers are stored in ascending pass order. The view builder stops scanning a def at the first layer whose pass is above the current one |
| 9 | u8 | light mode, used only when the map is lit (see [lmp.md](lmp.md)): 0 = shade by the cell's lmp level, 1 = always full bright (lamps, lit windows, signs), 2 = draw the B image (the darkest shade), 3 = do not draw at night (day shadows) |

A flat ground tile is one layer: 64x48 image at offset (0, 0), pass 0. Taller
pieces raise yoff (for example 64x61 with yoff 13).

### Flags (u16 at +4)

From the view builder `0x416480` and the movement code. Bit meanings are partly guesses:

| bits | behaviour seen in code | confidence |
|---|---|---|
| 0x21 both set | the cell is blocked: path/placement code refuses it (`0x41dab0`, cursor code in `0x4114b0`) | high for the behaviour |
| 0x04 | the cell belongs to a building interior. Pass-4 layers of such cells are hidden while a unit is inside one of the map's building rectangles ([map.md](map.md) block R) | high |
| 0x40 | when an object stands on the cell, draw def id+1 instead (alternate def, e.g. a door or a squashed prop) | medium |
| 0x48 / 0x50 | same swap to id+1, triggered by two other per-cell occupancy grids (`0x4c01a0`, and the next cell in `0x4c00d8`). **Guess:** neighbour occupancy | low |
| 0x02, 0x12 | used by line-of-sight / bullet code (`0x421c90`) to stop at sub-cell 31/32 of 33: a wall on one edge of the cell | guess |
| 0x100 | animated def: every 160 ms the next def (id+1) is shown, then it resets after 40 steps | medium |
| 0x200 | animated def: cycles defs id..id+6, one step every 180 ms | medium |
| 0x08, 0x10 others | not traced | unknown |

The off-map filler is def 1000 (flags `0x39`, one ground layer). Maps fill many
unused cells with it.

## How it was proven

- The loader at `0x41e510` reads exactly this structure, and the chain ends at
  EOF in all three files.
- An atlas of every Chicago image (501) renders cleanly in the game palette:
  ground diamonds, rail tracks, lamp posts with separate shadow images, trucks,
  wall panels, roof tiles and signs. None are sheared or ragged. The same holds
  for LA (565) and NY (379).
- B = `gamelt` row 8 of A, exact for every pixel.
- Full maps rendered from these defs ([map.md](map.md)) line up seamlessly.
  Roads, pavements, walls and roofs meet across cells. That confirms the layer
  offsets and sizes.

Proof images stay out of the repo.

## Open questions

1. Byte +2 (unit lift). Trace the unit/object draw (`0x41f2b0`) to confirm.
2. Flag bits `0x08`, `0x10`, `0x02`. Passability likely needs a sub-cell model
   (cells are 33 world units, see [map.md](map.md)).
3. Passes 2, 3 and 5 exist in the loop but no tile layer uses them. **Guess:**
   units and effects are drawn in those passes.
