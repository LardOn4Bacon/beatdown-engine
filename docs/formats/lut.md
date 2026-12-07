# Beatdown lookup tables `gamelt.lut` and `gametr.lut`

Status: layout and `gamelt` brightness scale decoded, high confidence. The
exact `gametr` blend formula is a **guess**. These are not palettes; they are
remap tables built from the game palette ([palette.md](palette.md)).

No standalone decoder is needed: `tools/mapfile.py` loads `gamelt.lut` when
`--lut` is passed, and image set B in a `.cti` is a baked `gamelt` row 8
([cti.md](cti.md)).

## `gamelt.lut` (4096 bytes)

Loaded by `0x40bf00` to `0x447cf0`. 16 rows x 256 bytes. Entry `row*256 + i`
is the palette index to use in place of index `i` at that brightness.

- Row 0 is identity.
- Row `r` (1..9) matches `nearest_colour(palette[i] * (1 - r/10))` for 93-99%
  of indices with the game palette, and for under 8% with every other colour
  table in `BEATDOWN.DAT`. So the table was built against that palette, at
  brightness `(10 - r)/10`.
- Rows 10-15 are all zero (unused, or "black").
- Light maps (`.lmp`) use rows 2..8. Row 8 (20 % brightness) is also baked
  into `.cti` image set B, exact for every pixel of all 1,445 images.

The lit blitter `0x40a4e0` indexes the table as `row*256 + pixel`. On a night
map, the view builder (`0x416480`) sets that row from the cell's `.lmp` value
when the layer's light mode is 0. See [lmp.md](lmp.md).

## `gametr.lut` (65536 bytes)

Loaded by `0x40bea0` to `0x437cf0`. 256 x 256 remap `tr[a][b]`.

Used by:

- `0x40a9f0`, the translucent tile blitter (mode `0x20`). It has two branches,
  one indexing `tr[dest][src]` and one `tr[src][dest]`, picked by a flag.
- `0x409be0`, a rectangle tint: `tr[dest][colour]`.

The table is not symmetric (about 4% of cells match their transpose). The
diagonal is identity (255 of 256 entries).

**Guess** at the blend, not confirmed: `tr[a][b] ≈ nearest_colour(a/3 + 2b/3)`.
Of the weights tried, this had the lowest mean error (about 6 per channel). A
plain 50/50 mean is a poor fit; 25/75 is closer but still not exact. Reproducing
the table bit-exact from the game palette would confirm the weights and the
distance metric.

## Open questions

1. The exact `gametr` formula and metric (see above).
2. Which flag in `0x40a9f0` picks `tr[dest][src]` vs `tr[src][dest]`, and which
   tile or effect uses that translucent path.
