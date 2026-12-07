# Beatdown light map `.lmp`

Status: decoded, high confidence. Decoder: `tools/mapfile.py` (`load_lmp` and
`render(..., lmp, lut)`).

```
mapfile.py --dat BEATDOWN.DAT --map maps/m2.map --cti maps/la.cti \
           --lmp maps/m2.lmp --lut gamelt.lut --out DIR
```

## Layout

40,000 bytes = `u8[200][200]`, index = `y*200 + x`, the same as the `.map`
grid. There is no header.

Value = **`gamelt.lut` row** for that cell. The shipped files use 2..8. 8 (the
darkest used, 20 % brightness) is about 80 % of cells. Lower values form pools
around street lamps.

## Loading (`0x416db0`)

Loaded only when settings byte 0x20 of the `.map` is non-zero. The name is the
`.map` path with its 4-character extension swapped for `.lmp`. It is read to
`0x453800` and copied to `0x4497b8`, the live light grid. A runtime routine
(`0x41e990`) writes into the live copy. **Guess:** muzzle flashes and fires
lighting cells. That is not traced.

**Caveat:** two shipped maps (`m1` / `M1` and `m4`) have a `.lmp` on disk, but
their night flag (byte 0x20) is 0, so the game never loads those files. A
decoder can still render a lit picture from them; that picture is not what the
game shows.

## How light is applied (view builder `0x416480`)

Per tile layer, by the layer's light mode ([cti.md](cti.md)):

| light mode | night map | day map |
|---|---|---|
| 0 | draw A through `gamelt` row = `lmp[cell]` | plain A |
| 1 | plain A (full bright: lamps, lit windows, neon) | plain A |
| 2 | draw B (= A through row 8) | plain A |
| 3 | not drawn (day-only shadows) | plain A |

Map objects queued in a cell also take the cell's lmp level. Lighting is per
whole cell, so pools look stepped in diamonds. That is how the game draws them.

`gamelt` / `gametr` layout and the blitters that use them: [lut.md](lut.md).

## How it was proven

- A night render of LA mission "O.G.'s Uncle" compared with the day render of
  the same map: bright pools sit under every street lamp, lamp heads and lit
  windows stay bright, lamp and tree shadows disappear at night, and the rest
  drops to about 20 %. Full-resolution crops of the same area were compared
  side by side.
- The lit blitter `0x40a4e0` indexes `gamelt` as `row*256 + pixel`, with row =
  the queued mode word, which is set from the light grid.

Proof images stay out of the repo.

## Open questions

1. What `0x41e990` writes into the live light grid (dynamic lights).
2. Whether any runtime code ever loads a `.lmp` when the night flag is 0
   (nothing in the map loader does).
