# Pathing and passability

These rules come from `beatdown.exe` (PE32, image base 0x400000). Each one names the function VA it came from. The text describes behaviour in my own words. No game data and no decompiled code are included. Items marked **guess** say what would confirm them.

Units: a cell is 33 px of world space, and a cell's centre is `cell*33 + 17`. Grid index = `y*200 + x`. Time is in ms. The map +x axis runs down-right on screen and +y runs down-left (see `docs/formats/map.md`).

## 1. Where blocking comes from

It comes from both files. Each cell's u16 in the `.map` grid picks a tile def in the city `.cti`. That def's 16-bit flags word (the same word `docs/formats/cti.md` describes) holds all of the static blocking. The flag accessor is `0x422f90(x, y)`, which reads map grid → def → flags. The map has no separate collision layer. Off-map cells use filler def 1000, whose flags are 0x39, so they are fully blocked.

### Flag bits (movement)

A movement bit only counts when **bit 0x01** is also set. Bit 0x01 is the "movement-relevant" master bit: a def with 0x10 but not 0x01 does not block walking.

| bit | meaning for movement | source |
|---|---|---|
| 0x01 | master: this def takes part in movement blocking | `0x41ddd0`, `0x41fd20`, `0x4203d0` |
| 0x08 | wall on the cell's **+y edge**, between (x,y) and (x,y+1) | `0x41ddd0` |
| 0x10 | wall on the cell's **+x edge**, between (x,y) and (x+1,y) | `0x41ddd0` |
| 0x20 | the cell can't be entered by a move going +x or +y, which works like walls on its −x and −y sides. Also, a cell with 0x21 can't be a path destination | `0x41ddd0`, `0x41dab0` |
| 0x40 | opening: cancels the 0x10/0x08 edge wall, but **only for the melee adjacency check** (0x50 on +x, 0x48 on +y), not for the path search | `0x40ea60` |
| 0x04 | building interior (hides the roof). It does not block | `0x421c90` (roof-rect lookup) |

A fully solid cell is **0x39** (master + both edge walls + the no-entry-from-west/north bit), so every side is closed. On M1 (LA) the used 68x50 area has these flag values: 0x00 ×2639, 0x39 ×343 (lamp posts, hydrants, map border), 0x04 ×146 (house floors), 0x13 ×97, 0x0b ×71, 0x17 ×31, 0x0f ×30, 0x1f ×11, 0x82 ×7, 0x11 ×6, 0x4e ×6, 0x4a ×4, 0x1b ×3, 0x3f ×3, 0x3d ×2, 0x3b ×1. In other words, walls and fences are almost always **edge walls** (0x11/0x13/0x0b/...), and fully solid cells are small props and the border.

So the original has **thin walls between cells as well as solid cells**. The rule "block when flags & 0x21 == 0x21" catches only the solid cells (and the destination rule). Every house wall and fence would be walkable through.

### Flag bits (sight / shots), for completeness

The line-of-sight tracer `0x420a60` steps one pixel at a time and stops at the first pixel that hits a sight wall. Bit **0x02** is the sight master bit, so a sight bit only counts with 0x02 set.

- 0x02+0x10: wall on the +x edge (it hits at sub-cell x = 31 or 32).
- 0x02+0x08: wall on the +y edge (sub-cell y = 31 or 32).
- 0x02+0x80: a post in the cell's +x+y corner (both sub-cell coordinates above 29).

If byte +1 of the tile def is non-zero, the tracer uses the next def (idx+1) instead. **Confirmed:** byte +1 is a runtime marker written only by the view builder `0x416480`, and it marks the *alternate* def, not the cell's own def. For each visible cell the builder clears byte +1 of the cell's own def, then, if the cell is drawn with its alternate def (idx+1), sets byte +1 of that alternate def to 1. The alternate is drawn when the def has flag 0x40 and a unit stands on the cell, or flag 0x48 / 0x50 with the neighbouring occupancy grids (cti.md). So the tracer's test reads the cell's own def, whose byte +1 the builder has just cleared, and the switch to idx+1 does not happen for a cell that is on screen. It is not an animated or opened state: the animation flags 0x100 and 0x200 never touch byte +1. A cell that is off screen keeps whatever byte +1 it had when last drawn. In practice the engine can treat sight as using the cell's own def. 0x20 plays no part in sight. So a fence 0x11 blocks walking but not shots, a 0x13 wall blocks both, and a 0x82 corner post blocks only sight.

## 2. The neighbour test (path search and helpers)

`0x41ddd0` expands one node of the search. With C = the current cell and the neighbour named by compass on the map grid (N = y−1, S = y+1, W = x−1, E = x+1), a neighbour is **rejected** if any of these flag tests hit:

| move | rejected when |
|---|---|
| N (0,−1) | N has 0x08 (with 0x01) |
| S (0,+1) | S has 0x21, or C has 0x09 |
| E (+1,0) | E has 0x21, or C has 0x11 |
| W (−1,0) | W has 0x11 |
| NW (−1,−1) | NW has 0x09 or 0x11, or W has 0x11, or N has 0x09 |
| NE (+1,−1) | NE has 0x09, C has 0x11, or N has 0x11 or 0x09 |
| SE (+1,+1) | SE has 0x21, C has 0x09 or 0x11, E has 0x09, or S has 0x11 |
| SW (−1,+1) | SW has 0x11, C has 0x09, or W has 0x09 or 0x11 |

("has 0x09" means both bits 0x01 and 0x08 are set, and so on.)

- **No corner cutting.** A diagonal is refused if either of the two orthogonal edges it would cross has a wall, checked on the cells that own those edges.
- **Asymmetry, faithful to the exe:** the 0x20 bit of the target is checked only on moves with a +x or +y component (E, S, SE). On N/W/NW/NE/SW moves only the edge bits matter. This is why 0x20 alone is never seen without 0x10/0x08 in real tilesets (M1 has none). Treat 0x39 as solid on every side.
- Neighbours outside the 200x200 grid are never generated, because the border is filler 0x39.
- **Expansion order** is NW, N, NE, E, SE, S, SW, W. It matters for ties (section 3).
- The same edge rules, in the same order, are used by the fallback helpers `0x41fd20`, `0x41fff0` and `0x4203d0` (section 5).

## 3. Search algorithm

`0x41dab0` is the entry point (unit, target x, target y, run flag). The search itself is `0x41ddd0` with the open/closed list helpers `0x41e330`–`0x41e4c0`.

- **8-way A\***. Step cost is **2 straight, 4 diagonal**, so a diagonal costs the same as two straight steps.
- **Heuristic:** squared Euclidean distance in cells, `dx² + dy²`. It is not admissible, so in practice the search is close to greedy best-first. Paths hug the straight line to the target and are not always the shortest. An engine that wants identical routes must use the same g and h. Plain 8-way A* with uniform cost gives different (shorter) routes.
- **Open list** is kept sorted by f = g + h. A new node goes **before** existing nodes with an equal f (last in, first out on ties). Nodes are expanded in the order from section 2.
- **Search limit:** the search fails after **more than 500 node expansions**. The path buffer holds 800 cells.
- **Immediate failures** (no search runs): the target cell is occupied by a unit, or its flags include 0x21.
- **Already at target:** if the unit already has a path whose last cell is the target, it returns success without doing anything.
- **Mid-step re-plan:** if the unit is between cells, the new search starts from the cell it is stepping into, and that step is kept as the first path entry. Units don't snap back.
- **Units are walls:** every cell holding a unit (friend, enemy or neutral) is treated as blocked during the search. This is a snapshot: the grid is read once when the search runs.
- A failed search leaves the unit with no path. Callers handle the fallback (section 5).

## 4. Units, occupancy and contention

- **Occupancy grid** (`0x4c00d8`): one byte per cell holding the unit slot, or 0xFF for empty. One unit per cell, and no overlap ever.
- **During a step** the unit's pixel position is interpolated from step start to end time (`0x417c90`). Its grid entry moves to whichever cell the interpolated position is currently over, so it switches about halfway. At step end it is set to the step target exactly (`0x417e30`, `0x418240`).
- **Step time** = the unit type's walk step (or run step when running) for every step, **diagonals included**. A diagonal step takes as long as a straight one, even though the search costs it double (`0x417e30`/`0x418240`, unit table fields 0x08/0x0a, see `units.md`).
- **Before each step** (`0x417920`), the next path cell must be free in the grid, **and** no other unit in the 8 cells around that cell may currently be stepping into it. This check is a reservation: two units can't start into the same cell. Whoever checks first wins, in unit-slot update order.
- **Blocked step:**
  - If the blocked cell is the **final** cell of the path, the unit stops right away.
  - Otherwise the unit goes to frame 0 (stands) and starts a wait timer. Each update it re-checks the cell. If the cell frees up, it carries on along the same route.
  - When the wait runs out, it calls a re-path **to that blocked next cell**, not to the original destination. If that cell is still occupied, the search fails immediately (section 3) and the unit **stops**. If it is free by then (it was only reserved), the new path goes there, and the rest of the old route is dropped.
  - Wait length: **2000 ms** for units of the local player (`0x417e30`, called from the player-unit update `0x421c90` when the owner equals the local player); exactly: re-path once more than 2000 ms have passed. **3000 ms** for all other units: AI gangs, neutrals, remote players (`0x418240`, called from `0x421630` and others); re-path once 3000 ms or more have passed.
  - In `0x418240`, units whose current order is 0x11 or 0x12 (chase/attack orders, see `ai.md`) don't wait at all. They stop at once and let their AI re-issue a path on its next pass.
  - If the re-path fails and the order was 0x0b, the order is cleared.
- **No swapping, no pushing, no "ask the blocker to move".** Two units walking head-on into each other both wait, then both give up. The result is a stand-off that ends when one of them gets a new order (from an AI pass or a player click).
- **Stopping** (path exhausted or given up) always does the same thing: run flag off, frame 0, and the idle timer set to `now − rand()` (section 6).

## 5. Choosing destinations (fallbacks)

- **Player move order** (`0x418790`):
  - A new move order is accepted only if the clicked cell differs from the last one **and** at least **500 ms** have passed since the last accepted order.
  - One unit: it paths straight to the clicked cell. If that fails it gets no path, with no fallback.
  - Group whose bounding box is **under 133 px (about 4 cells)** on both axes: formation move. Each unit targets click + (its position − box centre)/33, clamped to 2..W−2 and 2..H−2. If that path fails, it uses the free neighbour of its target nearest to itself (`0x4203d0`) and paths there.
  - Larger group: every unit paths to the clicked cell, with the same nearest-free-neighbour fallback.
- `0x4203d0(from, target)`: of the target's 8 neighbours that are free and enterable from the target under the edge rules, it returns the one with the smallest squared distance to `from`. It returns 0 if there is none.
- `0x41fff0`: used to approach another unit. It tries the target's neighbours in NW..W order and takes the first one the search reaches.
- `0x41fd20`: the first free, enterable neighbour of a cell, in NW..W order.
- **Moving targets:** a player's units never follow a moving target. A player attack order fixes the target cell at click time and plans a walk once (see [combat.md](combat.md) section 2). Computer-run units re-path each time they are standing and out of range or sight, up to 10 times per order (combat.md section 2.4).

## 6. Idle-cycle pause (unit table word 6, offset 0x0c)

This is covered in `units.md` §4 and restated exactly here:

- `rand()` is the C runtime LCG at `0x4247a0` and returns 0..32767. Both callers mask the result (`& 0xfffff`), but the mask never changes anything.
- When an idle cycle wraps back to frame 0 (`0x41f0f0`), or a walk ends (`0x417e30`, `0x418240`), the idle timer is set to `now − r`, with r drawn from rand().
- The next idle cycle starts once `now − idle_timer ≥ idle_pause`. So the wait is `max(0, idle_pause − r)`, with r uniform on 0..32767. Frames within a cycle still advance at the idle frame period.
- For a 20000 ms pause, about 39% of waits are 0, and the rest are uniform up to 20 s. For type 3 (pause 1) the wait is always 0.

## How this was proven

- Every rule above was read from the named functions in a Ghidra decompile and a capstone disassembly of the user's own exe. The blocked-step branches (wait thresholds, the order 0x11/0x12 skip, the re-path target) were checked instruction by instruction.
- **Render check:** on the user's machine (not committed), a passability overlay of M1 was drawn from the real `.map` grid and `la.cti` flags. It used the existing `tools/mapfile.py` / `tools/cti.py` decoders, coloured 0x39 cells red, and drew lines for 0x11 (+x edge) and 0x09 (+y edge). The red cells land exactly on lamp posts, hydrants and the map border. Edge lines run along every fence and the footprint of every house wall, with breaks along some walls (**guess:** doorways; confirm by test-walking a unit into a house in the original). House floors (0x04) and all streets and yards stay open. That matches the rules: walls are thin edges, not solid cells.

## Open guesses

1. Tile def byte +1: resolved, see section 1. Only open point: whether an off-screen cell can keep a stale byte +1 from an earlier frame and so change sight for a shot that crosses it. Confirm by checking whether the builder clears byte +1 of defs of cells outside the view (it clears only the cells it draws).
2. Same-tick cell contest: resolved. The main tick calls `0x421c90` (slots 0-127, gang members), then `0x4217e0` (slots 128-199, neutrals), then `0x421630` (slots 200-215, cops), and each loop walks its slots in ascending order. A unit that starts a step writes its destination cell into its own record (`0x417e30` for the local player, `0x418240` for the others) at once, and the next-step check `0x417920` refuses a cell that another unit is stepping into. So the unit updated first in that order gets the cell, and the later one is blocked.
