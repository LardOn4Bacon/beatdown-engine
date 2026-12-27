# Map objects, buildings and mission settings (`.map` blocks 5, 6, 7, 11)

Status: decoded, high confidence for placement, owner, type, facing, hit points,
patrol routes, building tables and win conditions. A few bytes are still
unknown and are marked **guess**.
Decoder: `tools/mapobjects.py` (uses `mapfile.py`, `cti.py`, `sprites.py`,
`datfile.py`, `palette.py`).

```
mapobjects.py dump   --map maps/M1.map
mapobjects.py render --dat BEATDOWN.DAT --alforno res/alforno.23 --map maps/M1.map --out DIR [--rings]
```

Block numbers refer to the table in [map.md](map.md). All values are little
endian.

## Block 7: unit records (216 x 164 bytes, loaded to `0x49e920`)

Every person on the map is one record. There are no separate "object" records:
props, cars and buildings are tiles (see [cti.md](cti.md)).

### Slots

| record index | who |
|---|---|
| 0-31 | red gang (owner 0). The player's gang in single-player |
| 32-63 | yellow gang (owner 1) |
| 64-95 | blue gang (owner 2) |
| 96-127 | green gang (owner 3) |
| 128-215 | neutrals (owner 4): civilians, hookers, cops, shopkeepers |

A slot is in use when its state byte (+0x22) is below `0xFE`. Unused slots hold
`0xFE` there and zeros or stale editor values elsewhere. After the load
(`0x416db0`) the game counts the used slots in each 32-slot block as that
gang's member count. In all 22 shipped maps (1606 used records) the owner byte
always equals `index / 32` for slots below 128 and 4 above, and +0x00 always
equals the index.

Unit identity is the slot index. The per-cell occupancy grid at `0x4c00d8`
stores the slot index (`0xFF` = empty), and win conditions name targets by slot
index.

### Record layout

"file" = what shipped maps contain. "runtime" = the field is only written by
the running game (saves keep it). Runtime fields are zero in all shipped maps,
except +0x94 / +0x98, which hold stale editor timer values.

| off | type | field | notes |
|---|---|---|---|
| 0x00 | u16 | id | = slot index |
| 0x02 | u16 | x | world position, 33 units per cell (cell x = x / 33) |
| 0x04 | u16 | y | cell y = y / 33. Grid index = cell_y * 200 + cell_x |
| 0x06 | u16 | step x | movement target of the current step. Equals x in files |
| 0x08 | u16 | step y | equals y in files |
| 0x0a | u16 x2 | previous x, y | runtime |
| 0x10 | u32 x2 | step start / end time (ms) | runtime |
| 0x18 | u32 | path buffer | runtime pointer (array of u32 cell indices) |
| 0x1c | u16 | path length | runtime |
| 0x1e | u16 | path position | runtime |
| 0x21 | u8 | order | AI/command state, 0 in files. Runtime values seen in code: `0x0d`-`0x0f` (approach / deal with a neutral), `0x15` (draws a countdown bubble) |
| 0x22 | u8 | action | 0 idle, 1-2 walk, 3-4 attack, `0x16` hit/dying, `0x17`-`0x18` dead, `0xFE` unused slot. 0 in all used file records |
| 0x24 | u8 | owner | 0 red, 1 yellow, 2 blue, 3 green, 4 neutral |
| 0x26 | u8 | unknown | 0, or 4 on some neutral types 11-13 (**guess:** behaviour variant) |
| 0x28 | u32 | target | runtime pointer to another record |
| 0x2c | u8 | ammo | rounds carried (0-100 in shipped maps). Ammo is not in the unit-type table (units.md). The gang AI refills it when it picks a target, so 0 on a gang unit is harmless (ai.md) |
| 0x2d | u8 | running | runtime; picks the run animation |
| 0x30 | u16 | money | cash carried. Moves between units when pimping or mugging (`0x401480`, `0x401810`). The carry limit comes from the unit-type table. A dead unit that still has money gets an extra marker (**guess:** dead loot to pick up) |
| 0x32 | u16 | cash cap | the most cash this unit can carry. Spawned units copy the type table's cash cap (units.md). The record can differ: M1's Pipeguys hold 400 where the table says 600 |
| 0x36 | i16 | hp | current hit points. The unit is alive while > 0 |
| 0x38 | i16 | max hp | the health bar shows hp / max hp. Shipped values match the type table default in most records |
| 0x3c | u32 | timer base | the loader sets it to the current time |
| 0x40 | u8 | route position | runtime index into the waypoint list |
| 0x41 | u8 | unknown | 1 in every used record |
| 0x44 | u32[10] | waypoints | cell index `y*200 + x`. The first one is usually the spawn cell |
| 0x6c | u16[10] | waits | ms to wait at each waypoint (0 = walk on). Values seen 5000-60000 |
| 0x80 | u8 | waypoint count | 0-10 |
| 0x81 | u8 | loop | 1 on some routed units (**guess:** repeat the route; 0 = stop at the end) |
| 0x84 | u32 | countdown end | runtime, shown with order `0x15` |
| 0x88 | u32 | effect timer | runtime |
| 0x8c | u8 | unit type | 0-9 gang types, 10-17 neutral types. Picks the sprite bank and the unit-type row |
| 0x8d | u8 | facing | 0-7, see below |
| 0x8e | u8 | overlay | runtime; extra sprite drawn when +0x91 != 0 (**guess:** held weapon) |
| 0x8f | u8 | frame | animation frame 0-7. Files hold the frame the editor saved |
| 0x90 | u8 | marker | runtime; which selection marker to draw |
| 0x92 | u8 | selected | runtime |
| 0x93 | u8 | effect frame | runtime |
| 0x94 | u32 x2 | last frame time, idle timer | runtime. Shipped maps hold stale editor values here; ignore them |
| 0xa0 | u8 | effect kind | runtime, 1-3 |
| 0xa1 | u8 | effect frame time | the loader sets 220 (ms) |

Unknown bytes not listed are 0 in every shipped record.

### Facing

Direction from the unit toward where it is going, in map axes (`0x41ece0`):

| dir | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| map step | +x | +x +y | +y | -x +y | -x | -x -y | -y | +x -y |
| on screen | down-right | down | down-left | left | up-left | up | up-right | right |

### Sprite bank

The sprite loader (`0x4221d0`) reads `alforno.23` banks in order into four
tables, one per owner, each holding 10 unit types plus a shared neutral range:

- owner 0-3, type 0-9: bank `owner*10 + type`
- owner 4, type 10-17: bank `30 + type` (banks 40-47)

Inside a bank (`0x4225e0`, see [sprite-container.md](sprite-container.md)): 6
actions x 8 facings x 8 frames, each as a sprite plus an outline record.
The unit blitter (`0x41f2b0`) picks the action from the state byte:

| state +0x22 | action slot |
|---|---|
| 0 idle | 0 |
| 1, 2 walking | 1 (3 while running) |
| 3, 4 attacking | 2 |
| `0x16` | 4 (hit / dying) |
| `0x17`, `0x18` | 5 (dead) |

The frame is +0x8f and the facing is +0x8d. Frame timing per type comes from
the unit-type table (see Rules below).

### Neutral types (from the sprite sheet and shipped data; 15 and 17 named from the exe, see [../rules/units.md](../rules/units.md))

| type | look | max hp in maps | slots used |
|---|---|---|---|
| 10 | grey-clothed man | 280 | 136-175 |
| 11, 12, 13 | civilians | 50-60 (higher for story targets) | 128-175 |
| 14 | woman in a red dress (hooker) | 60 | 168-175 |
| 15 | chemist (white shirt) | 32000 | 184-199 |
| 16 | police officer | 160-300 | 200-215 |
| 17 | ammo clerk | 32000 | 128-135 |

32000 hp effectively means unkillable.

### Screen placement of a unit

The view builder (`0x416480`) queues units in pass 1, before the pass-1
layers of the cell they stand in (see [map.md](map.md)). The unit's cell row is
raised by the cell's def `unit_dy`. The renderer here puts the unit position
at `((x - y) * 32 / 33, (x + y) * 24 / 33)` and the 84x90 frame with its pixel
(42, 70) on that point. **Guess:** the exact anchor. The standing frames' feet
sit near row 70, and units land on pavement and floors in the renders. The
precise offset is in the unit blit (`0x41f640`), and comparing a screenshot of
a mission start would settle it.

## Block 5 (R) and block 6 (S): buildings

Both are lists of rectangles `(left, top, right, bottom)` as i32, in cells.
The list ends at the first entry whose `left` is <= 0.

- **R** (`0x472d08`, up to 64 entries): roof rectangles. While the player's unit
  stands inside one, the game hides that building's roof layers (flag `0x04`,
  see [cti.md](cti.md)). Bounds are inclusive.
- **S** (`0x4533f8`): building interiors, up to 60 rectangles in bytes
  `0x000`-`0x3bf`. Bytes `0x3c0`-`0x3fb` hold one **kind** byte per rectangle,
  in the same order. In most LA and Chicago maps S lists the same rectangles as
  R, in a different order. In the NY maps one R roof block is split into
  several S rooms (m11: 4 roofs, 20 rooms), so S is per shop or room and R is
  per roof. The game tests a point against S with the Win32 `PtInRect` rule
  (right and bottom edges are outside). The unit AI target search (`0x421310`,
  within 6 cells) only accepts targets inside an S rectangle of kind 5.
  Kinds seen: 0-7, mostly 5. In "Protection" the market that must be defended,
  `(51,68)-(56,75)`, holds the reach cell and has kind 4. No code reads any kind except 5: the kind array is referenced once in the
  exe, in the cop trespass test `0x421290` (see [../rules/ai.md](../rules/ai.md) section 5). From the shipped maps, kinds 0-3 are the home rectangles of gangs 0-3, kind 6 holds the ammo clerks (type 17), and kinds 4 and 5 hold pedestrians. The names of the other kinds are a guess.

The count of S entries is kept at `0x4537f4`. Saved games store R and S
verbatim.

## Block 11: mission settings (52 bytes at `0x472cd0`)

Win and lose checks run in `0x4132c0`. Most run every 4 s; the reach-a-cell
check runs every frame.

| off | type | field |
|---|---|---|
| 0x00 | u8 | eliminate: 1 = the mission is won when every gang flagged below has no members left |
| 0x02-0x05 | u8[4] | per gang 0-3: 1 = this gang must be wiped out (in multiplayer the game rewrites these for the other players) |
| 0x06 | u8 | kill count: 1 or 2 = the mission is won when that many target records are dead (state > `0x16`) |
| 0x08, 0x09 | u8 | target slot indices for the kill check |
| 0x10 | u8 | protect: 1 = the mission ends when the record at 0x12 dies, without setting the won flag |
| 0x12 | u8 | protected slot index |
| 0x1a | u8 | reach gang: a gang 0-3 |
| 0x1b, 0x1c | u8 | reach cell x, y. When x != 0 and a unit of the reach gang stands on that cell, that gang is marked as the winner and the mission ends |
| 0x20 | u8 | night: load `<map>.lmp` (see [lmp.md](lmp.md)) |
| 0x24 | u32 | CD music track, passed to the CD player at `0x413dd0`. Confirmed: 2 or more plays exactly that disc track, looped; below 2 (all shipped maps) picks a random track in 5..14. Details in [../rules/audio-video.md](../rules/audio-video.md) |

Other bytes are 0 in all shipped maps and nothing reads them.

A flagged gang with no units on the map counts as already wiped out. m7 flags
all three rivals, but only blue has units, and its briefing asks only for blue.

The mission always ends as lost if the player's gang has no members left. A
mission ends as won when the player's gang status (`0x448d68 + gang*0x34`) is 1
at the end. "Reach" sets the status of the reach gang, so a reach gang other
than the player is a defend mission.

Shipped campaign settings, which match the briefings:

| map | settings | briefing objective (paraphrased) |
|---|---|---|
| m1 | eliminate yellow | wipe out a small rival crew |
| m2 | kill slot 141 (neutral, 120 hp) | kill a shopkeeper |
| m4 | eliminate yellow; yellow wins on reaching (55,71), inside the kind-4 market rectangle | keep rivals out of a market |
| m5 | red wins on reaching (19,105) | make a delivery across town |
| m6 | kill slot 64 (blue type 2) | kill the blue gang's leader |
| m11 | kill slot 116 (green type 1) | kill one target |
| m12 | kill slots 108 and 69 | kill two targets |

## How it was proven

- All 22 maps parse. All 1606 used records have id = slot, owner = slot/32 (4
  for neutrals), state 0, and every runtime pointer zero.
- Units drawn from `alforno.23` on the map renders, in game draw order:
  - LA "Terminate Wannabes": the 3-man red crew stands together on the
    sidewalk at the top corner. Yellow wannabes sit inside their walled yard
    and house in the far corner. Civilians stand in yards and a cop is on the
    corner. Units inside houses are covered by the roofs, which is how the game
    draws a building the player is not in.
  - Chicago "Warehouse District": 14 red units in a street group by the tank
    farm entrance. Blue units stand between boxcars in the rail yard. Units
    standing behind tanks are hidden by them.
  - In every gang the sprite colour matches the owner: red, yellow, blue and
    green clothes.
- Patrol waypoints decode to cells next to the unit and along streets, and the
  first waypoint is the spawn cell in all but 7 of the routed records.
- The settings decode to objectives that match every campaign briefing (table
  above).

Proof images stay out of the repo.

## Rules data found on the way (not specified here)

- Unit-type table at `0x433d50`: 18 rows of 26 bytes (13 u16), one per unit
  type. Known columns: +0x02 walk frame time, +0x04 run frame time, +0x06 /
  +0x0c idle animation timing, +0x08 time per movement step, +0x18 money
  carry limit. +0x14 matches the max hp in maps (**guess:** default max hp). The rest is unit stats work for `docs/rules/`.
- Per-gang state, 0x34 bytes each at `0x448d68`: +0x00 won flag, +0x12 cash,
  +0x16 / +0x20 live member counts.

## Open questions

1. The exact sprite anchor (see Screen placement).
2. +0x26 (partly known: ai.md section 7) and the S kind values. +0x2c is ammo, +0x32 is the cash cap and +0x81 is loop vs. ping-pong (ai.md section 3).
3. Which neutral type is which character. The briefings name some
   characters, but the map does not store names.
