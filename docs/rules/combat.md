# Combat: attacks, projectiles, damage, ammo

Status: decoded from `beatdown.exe`. The function VA is given for each rule. Unconfirmed items are marked **guess**. When an attack fires during its 8-frame cycle comes from [units.md](units.md) section 4. This page covers what each action does.

Positions are world pixels, 33 per cell (cell = pos / 33, cell centre = cell*33 + 17). Record offsets refer to the unit record in [../formats/map-objects.md](../formats/map-objects.md).

## 1. Unit combat fields

| field | meaning |
|---|---|
| table `attack` (+0x12) | base damage |
| table `defense` (+0x10) | flat damage reduction |
| record `+0x34` (u8) | attack bonus (CRAZZ candy, +2 per dose) |
| record `+0x35` (u8) | defense bonus (NOPAIN candy, +1 per dose) |
| record `+0x36` (i16) | hp. The unit dies when hp <= 0 |
| record `+0x2c` (u8) | ammo |
| record `+0x23` (u8) | attack-in-progress flag |
| record `+0x3a` (u16) | target cell (`y*200 + x`) |
| record `+0x28` | target unit pointer, used by orders |

## 2. Starting an attack

### 2.1 The player order: one cycle per click

The attack command is **Ctrl + left click** with a selection (cursor mode 5, built at `0x411a37`; the click is handled in `0x411bd0`, which calls `0x40e8b0`). The click names either a unit (the first unit whose screen rectangle holds the cursor, any owner) or just a cell. Nothing in the order filters by owner, range, ammo or target state.

`0x40e8b0` walks the selection list. For each member:

1. It skips the member if its attack flag (`+0x23`) is already set.
2. It skips the member if the member has a path whose **final cell is less than 2.0 cells (Euclid, in cells) from the clicked cell**. That keeps a melee unit that is already walking to the target from being reset.
3. Otherwise it cuts the path down to the step in progress (`0x40c9e0`: the unit finishes the cell it is entering, then stops) and starts the attack (`0x40e750`; the network variant `0x40e7d0` also sends a sync message): state 3, attack flag on, frame 0, **target cell = the clicked unit's cell, or the clicked cell**. If a unit was clicked its pointer goes into `+0x28`, but nothing in the player's cycle reads it.

The cycle then runs from the think routine (`0x40ccb0`, driven from `0x421c90`) once the unit has no path. It fires at the **cell stored at click time**. The target is not tracked, so if it walks away before the shot, the shot goes where it was (bullets still fly the full 350 px past that cell, section 3). The cycle's frame timing is in [units.md](units.md) section 4.

**It does not repeat.** When the frame passes 7 the unit goes to state 0 and the target cell is cleared (`0x40ccb0`). Nothing re-issues the order for a player unit. In `0x421c90` a unit owned by the local player does only two things: walk if it has a path, otherwise run the attack cycle if a target cell is set. Auto-targeting (`0x421a00`) and the order handlers `0x401df0` / `0x401ad0` are called only for computer-run gangs (a gang whose gang-block `+0x2c` flag is set; see [ai.md](ai.md)).

What ends a player cycle early, all of them in `0x40ccb0` and its class routines:

| end | what happens |
|---|---|
| frame passes 7 | normal end. State 0, target cell cleared |
| ammo too low (classes 1-4) | cancel at once (`0x40c9a0`: state 0, frame 0, target cleared, click sound for the local player). The ammo check runs on every think tick, not only frame 0, so a class 2 or 3 unit that has just fired its last round stops the cycle early |
| melee target not adjacent, or a wall edge in the way | the unit is sent walking and the attack is cancelled (section 6) |
| new Ctrl+click | allowed once the class's "stop" frame has cleared the attack flag (stop frames, units.md section 4: class 1 and melee 3, class 2 4, class 3 5, classes 4 and 5 6, class 6 7). It restarts at frame 0 on the new cell |
| the unit dies | the update loop runs the death routine instead |

Nothing in the player cycle looks at the target's death, distance, sight or cuffed state. A shot at a dead target's cell is just a shot.

**Click-spam quirk (confirmed from the code):** a click while the attack flag is clear (after the stop frame, before frame 7) restarts the cycle at frame 0. So clicking repeatedly shortens the effective cycle, e.g. class 1 can go from 8 frames to 4 (shot at frame 2, click at frame 3, next shot at frame 2 again). Proof: the click handler `0x411bd0` calls `0x40e8b0` on each fresh left-button press. `0x40e8b0` skips a member only while its attack flag `+0x23` is set, and otherwise calls `0x40e750`, which sets state 3, sets the flag, and sets the frame `+0x8f` to 0. The class routines clear `+0x23` at their stop frame (class 1 `0x40d4b0` at frame 3, and the others at theirs) while the frame keeps advancing to 7 in `0x40ccb0`, so the window between the stop frame and frame 7 accepts a new click. Nothing was played, but the behaviour follows from these steps with no other condition.

**Retaliation:** a player unit that is idle (state 0, no attack flag) and is hit by another owner starts one cycle at the attacker (`0x40cb20`, then `0x40e750`). One cycle only, same rules as above.

### 2.2 Computer-run units and cops

Computer-run gangs and cops use the order handlers instead, and those do repeat. See [ai.md](ai.md) and section 2.4 below.

### 2.3 Closing in (`0x40ca30`)

Used when a computer-run unit, cop or retaliator is given a target. If the target is farther than **231 px** (7 cells) on either axis (**53 px**, about 1.6 cells, for melee class 7), the unit paths toward it (`0x41fff0`, nearest reachable free neighbour of the target's current cell) and does not attack yet. Otherwise it starts an attack. Units with class 0, units with hp <= 0, and units with an order above `0x14` (for example cuffed) cannot be told to attack. On success it sets order `0x12`, target pointer `+0x28`, and resets the retry counter (`+0x2e`) to 1.

### 2.4 Group attack

**Player group.** One Ctrl+click gives **every** selected member its own attack order on the **same target cell**, in selection-list order, each by the rules in 2.1. There is no group leader and no shared state. Consequences:

- Ranged members each shoot from where they stand. Each bullet flies from its own position toward the cell (350 px long), so members who stand in different spots fire along different lines.
- Melee members each check adjacency on their own at frame 0. A member that isn't adjacent picks the free neighbour of the target nearest to itself and walks there (section 6). The choice only looks at which cells are occupied right now, with no reservation, so two members that decide before either has arrived can pick the same neighbour. The second then runs into the normal blocked-step rules in [pathing.md](pathing.md).
- Members already attacking, or already walking to within 2 cells of the click, are skipped (2.1 steps 1 and 2). The others in the group still get the order.
- **No re-pathing after the click.** The cell is fixed at click time, the walk is planned once, and nobody follows a moving target. After a melee member arrives it stands idle (section 6) until the player clicks again.

**Computer-run group.** Each member holds its own order `0x12` and target pointer; nothing is shared. Each time a member is standing (state 0) with that order, `0x401df0` runs:

- target hp <= 0: the order and target are dropped;
- target within **350 px** (310 for Illinator, type 3) and a clear line (`0x420a60`), and the unit isn't mid-cycle: ammo := 20 and a new cycle starts at the target's **current** cell (`0x40e9a0`). This is the repeat. It applies to melee units as well, which gives the walk-then-strike loop (section 6);
- otherwise: the retry counter `+0x2e` goes up by 1. If it was already above 10 the order is dropped. If not, the unit re-paths to the nearest reachable free neighbour of the target's **current** cell (`0x41fff0`) and keeps the order.

So a computer-run unit re-paths each time it is standing and out of range or out of sight, as soon as its last walk ends (path end or blocked stop, see pathing.md section 4). There is no timer. The counter only resets when a new order is given (`0x40ca30`, `0x421a00`), so successful attack cycles don't reset it: **10 re-paths in total per order**, and the 11th failing pass drops the order. A moving target is followed only through these passes. While the unit is mid-walk (state 1) or mid-cycle (state 3) it does not look at the target at all.

Cops use `0x401ad0` with counters 9 (pursuit) and 15 (fight), see [ai.md](ai.md).

## 3. Shots and projectiles (`0x40df10` creates them, `0x40e260` moves them)

Each shot, throw or flame burst creates one projectile (a 52-byte heap node in a linked list) and takes 1 off the shooter's ammo. Damage is fixed when the projectile is fired: `damage = table attack + shooter's +0x34`.

| kind | who | path | flight time | hits |
|---|---|---|---|---|
| 0 bullet | every ranged class except Illinator and Shredda | straight line from the shooter toward the target cell centre, always **350 px** long (it flies past the target) | 600 ms for the full length | the first enemy it touches, then it is gone |
| 1 fire bomb | type 3 Illinator | lobbed to the target cell centre, at most **310 px** away (farther targets are clipped along the line) | nominal 1200 ms | nothing in flight. Explodes on landing (section 5) |
| 2 flame | type 6 Shredda | straight, **90 px** long | 580 ms | every enemy it passes, every update, and it does not stop |

- Walls: if a wall (the line-of-sight test `0x420a60`) cuts the path, the end point is moved to the wall and the flight time is recomputed. **Guess:** it scales with the shortened length. Firing at a wall in the original and timing the impact would confirm it.
- Movement: the position is interpolated linearly between start and end by `(now - start) / (end - start)` (`0x40e260`).
- Hit test, each update, for kinds 0 and 2:
  - Below 15 fps, the projectile walks every pixel between its old and new position and takes the first cell holding a live unit (`0x40ce80`).
  - At 15 fps or more, it only checks the cell under its new position (`0x40ce10`).
  - The unit found counts as a hit only if its owner differs from the shooter's owner, it isn't the shooter, and it isn't dying or dead. A friendly in the way is ignored, and the bullet flies on.
- Bullet expiry: at the end of its flight a bullet snaps to the centre of the cell it reached and becomes an impact puff (kind 10) that lasts 8 updates. A fire bomb becomes the fire effect (kind 11) that lasts 18 updates. A flame just disappears. **Guess:** these counts are per frame, so their length depends on frame rate.
- Fire bomb arc: during flight the bomb's draw height comes from a byte table at `0x432520`, indexed by distance travelled (`0x40e260`). The bomb's frame turns every > 80 ms (8 frames).
- Flame frames advance every > 28 ms, up to frame 17, then hold.

## 4. Damage

Let `atk = table attack + attacker +0x34` and, on the target, `def = table defense` and `bonus = +0x35`.

| source | damage | minimum | from |
|---|---|---|---|
| bullet (kind 0) | `atk - def - bonus` | 1 | `0x40e260` |
| flame (kind 2) | `atk - bonus` (table defense ignored) | 1, per update while touching | `0x40e260` |
| melee strike | `atk - def - bonus` | if the result is below 1 it becomes **2** | `0x40d7e0` |
| fire bomb, centre cell | `atk + 10 - bonus` (table defense ignored) | none | `0x40dc00`, `0x40db60` |
| fire bomb, splash cells | `atk - bonus` | none | `0x40dc00`, `0x40db60` |

There is no random factor in damage, hit chance or range. The only randomness in combat is which unit is standing where.

The fire bomb has no minimum, so a target whose defense bonus is higher than the damage would be healed. Only NOPAIN 7 vs. a bomb of 60+ matters in practice, so this never happens with shipped stats.

Every hit (`0x40e260`, `0x40d7e0`, `0x40db60`):

1. subtracts the damage from hp;
2. starts the hit splash (blood.csp over the unit, see units.md);
3. marks the victim's gang "under attack" for 500 ms (gang block `+0x2e` = 1, `+0x30` = now + 500; see economy.md for the gang block);
4. if hp <= 0, credits the kill (`0x40edc0`, section 7), otherwise runs the victim's reaction (`0x40cb20`, see [ai.md](ai.md)).

## 5. Fire bomb explosion (`0x40dc00`)

When a fire bomb lands it:

1. snaps to the centre of the cell it landed in;
2. plays the explosion sound;
3. spawns the fire effect at that cell (drawn 24 px right and down of the centre);
4. damages whoever stands in the centre cell (+10) and then the neighbour cells, using the occupancy grid (one unit per cell).

The exe meant to hit all 8 neighbours, but its edge checks for the south and west sides are inverted (checked against the disassembly at `0x40dd7b`-`0x40dedf`, not only the decompile). In normal play the splash only reaches:

| neighbour (map axes) | hit when |
|---|---|
| N (x, y-1) | y-1 > 1 |
| NE (x+1, y-1) | y-1 > 1 and x+1 < map width |
| E (x+1, y) | x+1 < map width |
| SE, S, SW | only when y+1 > map height (never on a real map) |
| W, NW | only when x-1 < 1, i.e. at the left edge |

So a faithful engine hits **centre + N + NE + E**. An engine that wants the obvious intent hits all 8. Pick one and say which. Splash ignores owner, so it hurts your own members too (the manual warns about this).

## 6. Melee (class 7, `0x40d7e0`)

- **Frame 0 (the reach check).** The target cell (`+0x3a`) must be within 1 cell on both axes (Chebyshev), and `0x40ea60` must find no wall edge between the attacker and the neighbouring cell in the direction it faces (it returns 0 for a clear way; a 0x40 opening flag cancels an edge wall here, see [pathing.md](pathing.md) section 1). If both hold, the swing carries on.
- **If the check fails**, the unit sets off toward the target, and the attack is cancelled:
  - destination = the target cell itself if it is empty (the order was a click on ground); if it holds a unit, the free neighbour of the target nearest the attacker (`0x4203d0`);
  - it paths there (`0x41dab0`), then clears the attack flag, state, target cell and frame, whether or not the path search succeeded;
  - if there is no free neighbour (`0x4203d0` returns 0), nothing is cancelled. The unit stays in its cycle and swings at the cell it faces on frame 3 (**guess** that this is rarely seen; confirm by surrounding a target with units and ordering a melee attack).
- **On arrival, a player unit does not strike.** The walk ends, the unit goes idle, and the attack was already cancelled. The player has to Ctrl+click again. The walk was planned toward the cell stored at click time, so if the target moved meanwhile the unit still goes to that old neighbour and stands there.
- **On arrival, a computer-run unit or cop does strike.** Its order `0x12` is still set, so when the walk ends the order handler (`0x401df0`, within 350 px with a clear line) starts a new cycle at the target's current cell (`0x40e9a0`). Frame 0 then passes the reach check, and it swings. If the target moved away meanwhile, it fails the check again and re-paths (section 2.4, counter limit).
- Frame 2: swing sound.
- Frame 3: the strike hits whoever stands in the **cell the attacker faces** (`0x41ed40`), which is not necessarily the original target. Nothing happens if that cell is empty or the unit there is already dead. Damage applies to any owner. Hit sounds differ: one for type 2 (Queen B), one for types 7 and 8, none for the rest.

## 7. Kills and score credit (`0x40edc0`)

The victim's gang alive counter (gang block `+0x20`) goes down by 1. The killer's gang gets one tally by victim slot:

| victim slots | tally (killer's gang block) |
|---|---|
| 0-31, 32-63, 64-95, 96-127 | kills of gang 0 / 1 / 2 / 3 (`+0x02`, `+0x04`, `+0x06`, `+0x08`) |
| 200-215 (cops) | `+0x0a` (u8) |
| 132-169 (pedestrians) | `+0x0b` (u8) |
| 170-189 (hookers) | `+0x0c` (u16) |
| 128-131, 190-199 | nothing |

The score formula that uses these tallies is in [economy.md](economy.md).

## 8. Ammo

- Classes 1-4 need 1, 2, 3 and 1 rounds. The check runs on every think tick of the cycle (`0x40ccb0`), and if there isn't enough the attack is cancelled on the spot. Each shot takes 1. A player unit with no ammo just cancels every order. Nothing reloads it.
- Classes 5 (Illinator) and 6 (Shredda) are unlimited. Their byte still counts down and wraps, and the panel hides it.
- Melee uses none.
- Buying ammo: see [economy.md](economy.md).
- AI and cop units have their ammo set to 20 every time they pick or re-engage a target, and to 60 when an AI gang member is hit, so they never run dry ([ai.md](ai.md)).

## 9. Open guesses

- A player unit ordered while mid-step: the walking code (`0x417c90`, `0x417e30`) sets the sprite state back to 0 or 1, and nothing sets state 3 again when the cycle starts after the step. So it may fire while drawn as idle. Confirm by ordering a walking unit to shoot and watching the sprite. This affects drawing only.
- The first unit whose screen rectangle holds the cursor (list at `0x4a7380`) is the target. Whether that list holds all units or only visible enemies, and in what order, is not decoded.
- Flight time after a wall clip, and whether the impact effect counts frames or ms.
- The fire-bomb neighbour bug is real code. Whether the original really plays that way can be confirmed by throwing a bomb at a group standing south-west of the target.
- Whether melee members in a player group pick the same neighbour in practice. Inferred from the code (no reservation). Confirm by ordering three melee units to hit one target from the same side.
