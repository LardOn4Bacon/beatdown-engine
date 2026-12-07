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

- Player order (Ctrl+click, `0x40e8b0`): every selected member that isn't already attacking drops its path and starts **one** attack cycle at the clicked unit's cell, or at the clicked cell if no unit was clicked (`0x40e750`). Ranged units fire from where they stand. There is no range gate on the order itself. **Guess:** the player must click again to keep firing. No auto-repeat for player units was found (AI and cop units re-issue attacks themselves, see [ai.md](ai.md)).
- Closing in (`0x40ca30`, used by AI, cops and retaliation): if the target is farther than **231 px** (7 cells) on either axis (53 px for melee class 7), the unit paths toward it and does not attack yet. Otherwise it starts an attack. Units with class 0, units with hp <= 0, and units with an order above `0x14` (for example cuffed) cannot be told to attack.
- During the attack the unit turns to face the target cell at every think tick (`0x40ccb0`).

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

- Frame 0: the target cell must be within 1 cell (Chebyshev), with no wall edge between the attacker and the cell it faces (`0x40ea60` checks the cell edge flags). Otherwise the unit paths next to the target and the attack is cancelled.
- Frame 2: swing sound.
- Frame 3: the strike hits whoever stands in the **cell the attacker faces** (`0x41ed40`), which is not necessarily the original target. Nothing happens if that cell is empty or the unit there is already dead. Hit sounds differ: one for type 2 (Queen B), one for types 7 and 8, none for the rest.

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

- Classes 1-4 check ammo at frame 0 (1, 2, 3 and 1 rounds needed). If there isn't enough, the attack is cancelled. Each shot takes 1.
- Classes 5 (Illinator) and 6 (Shredda) are unlimited. Their byte still counts down and wraps, and the panel hides it.
- Melee uses none.
- Buying ammo: see [economy.md](economy.md).
- AI and cop units have their ammo set to 20 every time they pick or re-engage a target, and to 60 when an AI gang member is hit, so they never run dry ([ai.md](ai.md)).

## 9. Open guesses

- Whether player units auto-repeat attacks. Confirm by holding an attack order in the original and counting cycles.
- Flight time after a wall clip, and whether the impact effect counts frames or ms.
- The fire-bomb neighbour bug is real code. Whether the original really plays that way can be confirmed by throwing a bomb at a group standing south-west of the target.
