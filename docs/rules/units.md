# Units: type table, animation timing, attack and death timing

Status: decoded from `beatdown.exe` (VC++5, image base `0x400000`). Every rule names the function (virtual address) it came from. Anything not confirmed is marked **guess**, with what would confirm it.

Tool: `tools/unittypes.py beatdown.exe [--json]` reads the table straight from the user's exe and prints it with the column names below. Nothing from the game is stored in the repo.

## 1. Where the table is

18 rows (unit types 0-17) x 26 bytes, little endian, at **VA `0x433d50`** in `.data`.

VA to file offset: find the section that holds the address and use `file = VA - image_base - section.VirtualAddress + section.PointerToRawData`. For this exe:

| section | VirtualAddress | PointerToRawData | file = VA - |
|---|---|---|---|
| `.text` | `0x1000` | `0x400` | `0x400C00` |
| `.rdata` | `0x2F000` | `0x2E200` | `0x400E00` |
| `.data` | `0x32000` | `0x30800` | `0x401800` |

So the table is at **file offset `0x32550`**. `tools/unittypes.py` does the lookup from the PE headers instead of hard-coding it.

A unit's row is picked by its unit type byte (record `+0x8c`, see [../formats/map-objects.md](../formats/map-objects.md)).

## 2. Columns

| byte | type | name | meaning | read by |
|---|---|---|---|---|
| 0x00 | u16 | think_ms | think period. The attack logic runs once per period, and the attack animation advances one frame per period (section 4) | `0x40ccb0` |
| 0x02 | u16 | walk_frame_ms | walk frame period (slot 1) | `0x41f0f0` |
| 0x04 | u16 | run_frame_ms | run frame period (slot 3) | `0x41f0f0` |
| 0x06 | u16 | idle_frame_ms | idle frame period (slot 0) | `0x41f0f0` |
| 0x08 | u16 | walk_step_ms | ms to move one cell when walking. The same for straight and diagonal steps | `0x417e30`, `0x418240` |
| 0x0a | u16 | run_step_ms | ms per cell when the run flag (`+0x2d`) is set. Only neutrals run | `0x418240` |
| 0x0c | u16 | idle_pause_ms | pause between idle cycles (section 3) | `0x41f0f0` |
| 0x0e | u8 | - | always 0, never read | |
| 0x0f | u8 | attack_class | 0-7, picks the attack routine (section 4). 0 = cannot attack | `0x40ccb0` |
| 0x10 | u8 | defense | subtracted from incoming damage. The info panel shows defense + the unit's NOPAIN bonus | `0x40e260`, `0x40d7e0`, `0x415630` |
| 0x11 | u8 | - | 70 in every row, never read on its own | |
| 0x12 | u16 | attack | base damage. The info panel shows attack + the unit's CRAZZ bonus | `0x40df10`, `0x40d7e0`, `0x415630` |
| 0x14 | u16 | max_hp | starting and maximum hit points. Copied into record `+0x36` (hp) and `+0x38` (max hp) when a unit is spawned | `0x412210`, `0x421630` |
| 0x16 | u16 | - | 500 in every row except type 10 (0). No read found. **guess:** unused | |
| 0x18 | u16 | cash_cap | the most cash the unit can carry. Copied into record `+0x32` at spawn; every money transfer is clipped to it | `0x412210`, `0x401810`, `0x412b40`, `0x422860` |

Ammo is not in the table. It is record `+0x2c` (a byte; shipped maps hold 0-100). See [combat.md](combat.md).

## 3. Values per type (from the shipped exe)

| type | name | class | think | walk frm | run frm | idle frm | walk step | run step | idle pause | def | atk | max hp | cash cap |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | O.G. (leader) | 3 | 60 | 63 | 62 | 80 | 290 | 220 | 20000 | 5 | 20 | 120 | 1500 |
| 1 | The Don (leader) | 1 | 80 | 62 | 62 | 90 | 360 | 300 | 20000 | 7 | 14 | 80 | 3000 |
| 2 | Queen B (leader) | 7 | 60 | 72 | 72 | 80 | 360 | 300 | 20000 | 9 | 28 | 180 | 1500 |
| 3 | Illinator | 5 | 120 | 62 | 62 | 80 | 320 | 260 | 1 | 0 | 60 | 80 | 600 |
| 4 | Cappa | 2 | 90 | 57 | 62 | 80 | 270 | 150 | 20000 | 2 | 15 | 80 | 300 |
| 5 | Shorty | 4 | 90 | 62 | 62 | 80 | 360 | 300 | 20000 | 3 | 38 | 70 | 300 |
| 6 | Shredda | 6 | 50 | 64 | 62 | 90 | 290 | 210 | 10000 | 6 | 2 | 80 | 300 |
| 7 | Thug | 7 | 80 | 62 | 62 | 80 | 360 | 300 | 20000 | 8 | 14 | 100 | 600 |
| 8 | Pipeguy | 7 | 90 | 62 | 62 | 80 | 360 | 280 | 20000 | 8 | 20 | 110 | 600 |
| 9 | Gunman | 1 | 90 | 62 | 62 | 80 | 310 | 250 | 20000 | 6 | 20 | 130 | 300 |
| 10 | neutral, grey clothes | 0 | 90 | 62 | 62 | 80 | 600 | 600 | 20000 | 0 | 0 | 280 | 0 |
| 11 | pedestrian | 1 | 90 | 64 | 58 | 80 | 620 | 270 | 20000 | 1 | 12 | 60 | 100 |
| 12 | pedestrian | 7 | 90 | 62 | 62 | 80 | 560 | 280 | 20000 | 2 | 8 | 50 | 160 |
| 13 | pedestrian | 7 | 90 | 62 | 62 | 80 | 560 | 280 | 20000 | 1 | 12 | 52 | 100 |
| 14 | hooker | 0 | 90 | 68 | 59 | 80 | 580 | 260 | 12000 | 0 | 4 | 60 | 1000 |
| 15 | neutral, white shirt | 0 | 90 | 62 | 62 | 80 | 360 | 300 | 20000 | 2 | 12 | 32000 | 3200 |
| 16 | cop | 2 | 90 | 62 | 60 | 80 | 440 | 260 | 12000 | 8 | 16 | 350 | 600 |
| 17 | neutral, idle only | 7 | 80 | 62 | 62 | 80 | 660 | 600 | 20000 | 10 | 16 | 32000 | 600 |

How the names were matched: types 0-2 are the only ones that get the recruit button in the info panel (`0x415630`: type < 3), which fits the manual's three leaders. Each gang type's class, damage and hp match the manual's one-line description: O.G. fires 3-shot bursts and is the only type with a 128-round ammo cap (`0x4127b0`); The Don has the 3000 cash cap; Queen B has the best defense; Illinator is the only type whose shot is a lobbed fire bomb (`0x40df10`); Cappa fires 2 shots; Shorty has one heavy shot (38) and low hp; Shredda is the flame type; Pipeguy is the tougher of the two melee types, so type 7 is Thug. Type 16 is police: police officer sprites, and the cop routines only scan record slots 200-215, which `0x412210` reserves for type 16. Type 14 is the hooker (red dress sprite, the pimping code). **Confirmed from the exe:** type **17 is the ammo clerk** and type **15 is the chemist**. The cursor-mode picker `0x412880` gives the ammo-buy cursor (mode 10, click calls the ammo purchase `0x4127b0`) only when the unit under the pointer is in record slots 128-131, and `0x412210` puts type 17 in exactly those slots. It gives the chemist-menu cursor (mode 12, click opens the candy menu) only for slots 190-199, and `0x412210` puts type 15 in slots 190-198. The manual's portrait pictures agree: `images/clerk.jpg` is the white-vest, blue-jeans man of type 17, and `images/chemist.jpg` is the grey-clothed man of type 15. Type 17 has only idle sprites, which fits a clerk who never walks.

**Type 10 is still a guess.** It is not a shop: no cursor mode is tied to it, it never reacts when hit (`0x40cb20` skips type 10), and the mug cursor (`0x412880`) is offered only for types 11-14 or a dead body, so type 10 cannot be mugged either. It has cash cap 0 and 280 hp, stands still on every shipped map (no route), and sits outside every building rectangle. **Guess:** a plain bystander or scenery person, not one of the manual's clerks. Watching one in the original, or finding any code that treats type 10 specially, would settle it.

### Spawn slots per type (`0x412210`)

A new unit takes the first free record (state `0xFE`) in its type's range:

| type | record slots | owner |
|---|---|---|
| 0-9 | `owner*32` to `owner*32+31` | the gang |
| 10-13 | 132-168 | 4 (neutral) |
| 14 | 170-188 | 4 |
| 15 | 190-198 | 4 |
| 16 | 200-214 | 4 |
| 17 | 128-130 | 4 |

(The upper bound is exclusive in the exe, so the last slot of each range, for example 169, is never handed out by this function. Shipped maps can still place units there directly.)

## 4. Animation timing

Shared rule for every animated slot: a frame advances when `now - last_frame_time > period` (strictly greater), then `last_frame_time = now`. The clock is the game's millisecond timer. Because the stamp is reset to `now` rather than advanced by the period, each frame really lasts the period rounded up to the next game tick. Frames run 0-7.

### Idle (slot 0), walk (slot 1), run (slot 3), `0x41f0f0`

- Walk and run: every period, frame + 1, wrapping 7 -> 0. Run is used when record `+0x2d` is set.
- Idle: a frame advances when the idle frame period has passed **and** either the cycle is already running (frame != 0) or the idle pause has passed since the idle timer. When the cycle wraps to frame 0, the idle timer is set to `now - rand()`, where `rand()` is the C runtime's 0-32767. So the wait before the next cycle is `max(0, idle_pause - r)`: for a 20000 ms pause that is 0 about 39% of the time, otherwise uniform up to 20 s. Type 3 (pause 1) fidgets nonstop. (This replaces the earlier note in sprite-container.md that said the restart was almost immediate.)
- When a walk ends, the idle timer is set the same way (`0x417e30`).

### Attack (slot 2), `0x40ccb0`

States 3 and 4 draw slot 2 (`0x41f0f0`). Starting an attack (`0x40e750`, `0x40e7d0`, `0x40e9a0`) sets state 3, frame 0, the attack flag (`+0x23`) and the target cell (`+0x3a`).

The attack is driven by the think routine, not by the animation code:

1. When `now - last_think > think_ms` (record `+0x94` is the shared stamp), the unit turns to face the target cell. If the attack flag is still set, it runs its class's action for the **current** frame (table below).
2. Then frame + 1 and `last_think = now`.
3. When the frame passes 7, the attack is over: state 0 (idle), frame 0, target cell cleared.

So **one attack cycle is 8 frames, each lasting think_ms** (rounded up to the tick): 480 ms for O.G. and Queen B, 400 ms for Shredda, 640 ms for The Don and Thug, 720 ms for Cappa, Shorty, Pipeguy, Gunman and most neutrals, and 960 ms for Illinator. The animation always plays all 8 frames. Clearing the attack flag early only stops further actions.

Actions per class, at the frame where they fire:

| class | types | needs ammo at frame 0 | frame 0 | 1 | 2 | 3 | 5 | stop | routine |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 1, 9, 11 | >= 1 | | | shot (turns to target first) | stop | | 3 | `0x40d4b0` |
| 2 | 4, 16 | >= 2 | | shot (turns first) | | shot | | 4 | `0x40d570` |
| 3 | 0 | >= 3 | | shot (turns first) | | shot | shot | after 5 | `0x40d690` |
| 4 | 5 | >= 1 | shot | | | | | 6 | `0x40d370` |
| 5 | 3 | none | | | | throw | | 6 | `0x40d410` |
| 6 | 6 | none | range check, then flame | flame | flame | flame | flame (also 4, 6, 7) | after 7 | `0x40d260` |
| 7 | 2, 7, 8, 12, 13, 17 | none | reach check | | swing sound | strike | | 3 | `0x40d7e0` |

"Needs ammo": for classes 1-4, if ammo (`+0x2c`) is below the number, the attack is cancelled at once: state 0, frame 0, plus a click sound for the local player (`0x40c9a0`). Classes 5-7 never check. Every shot, throw and flame burst takes 1 off the ammo byte (`0x40df10`), including classes 5 and 6, which simply wrap the byte. The panel hides ammo for classes 5-7. What a shot, throw, flame or strike does is in [combat.md](combat.md).

### Death (slots 4 and 5), `0x420f90`

Checked every update for any unit with hp <= 0 (`0x421630`, `0x4217e0`, `0x421c90`):

| step | state | drawn | timing |
|---|---|---|---|
| dying | `0x16` | slot 4, frame 0-7 | frame + 1 when `now - stamp > 33` ms, so 8 frames take about 270 ms plus tick rounding. After frame 7 the unit moves to `0x17` and frame 0. The order (`+0x21`), candy effect (`+0xa0`) and hit splash (`+0x91`) are cleared |
| bleeding | `0x17` | bloodspt.csp frame `dir*8 + frame`, then slot 4 frame 7 of the unit on top, both with the normal blitter | frame + 1 when `now - stamp >= 121` ms, until frame 7 (7 steps, about 850 ms). Then it holds until `now - stamp > 15000` ms, then goes to `0x18`, frame 0 |
| fading | `0x18` | bloodspt.csp frame `dir*8 + 7` and slot 4 frame 7, both through the translucent blitter (`gametr.lut`, `0x40a9f0`) | a counter in `+0x8f` goes up when `now - stamp >= 1001` ms. When it reaches 2 (about 2 s) the record is freed (state `0xFE`) |

Entering `0x16` also plays a death sound: one sound for types 2, 5, 13 and 14 (the female characters) and another for everyone else. It also removes the unit from the selection list.

Slot 5 in `alforno.23` is empty because the dead pose is never stored there. The renderer draws the last dying frame on top of the blood pool instead (`0x41f2b0`).

Type 14 (hooker) does not stay dead. When hp drops to 0, the exe looks up who the occupancy grid lists in the dying unit's cell. If that is a type 14 (normally the hooker herself), she skips the death animation. She is put back at her home cell (record `+0x68`) at once, with full hp, no cash and a 23 s rest (`0x402410`). If the grid lists someone else (**guess:** she was mid-step, so the grid still names the cell she is leaving), she plays the normal death. When the fade ends she is respawned at her home cell, in single player and on the network host only. Watching a hooker die in the original would confirm it.

### Other short animations

- Hit splash: when a unit takes damage, `+0x91` = 1 and `+0x8e` = 0. blood.csp frame `+0x8e` is drawn over the unit, advancing every > 40 ms through frame 7, then it stops (`0x421630`, `0x4217e0`, `0x421c90`).
- Cash marker: after a mugging or a payout, `+0x92` = 1 and `+0x90` counts 0-15 at > 40 ms per step. The marker shares its timer stamp (`+0x9c`) with the hit splash.
- Candy sparkle (`+0xa0` = 1 NOPAIN, 2 CRAZZ, 3 both): a 5-frame overlay from the UI sheet, advanced every `+0xa1` ms. The loader sets 220, and each NOPAIN or CRAZZ purchase takes 20 off, down to 0 (`0x412570`, drawn in `0x41f640`).

## 5. Hit point regeneration

| who | rule | from |
|---|---|---|
| gang units, slots 0-127 | none. Healing only comes from HEAL candy | `0x421c90` (no regen code) |
| neutrals, slots 128-199 | every 15 s: hp + 5 (capped at record max hp `+0x38`) and cash + 5 (capped at record cash cap `+0x32`) | `0x4217e0` |
| cops, slots 200-215 | every 5 s: hp + 5, capped at the **table** max hp (350), not the record's | `0x421630` |

Regeneration stops once the unit is dying (state >= `0x16`).

## 6. Open guesses

- Name of type 10 (types 15 = chemist and 17 = ammo clerk are confirmed, section 3). Watch one in the original or find code that treats type 10 specially.
- Column `0x16` (500) has no known reader. Confirm by searching every read of `0x433d66`. None was found in the full decompile.
- Tick rounding: periods are compared against the game clock once per main-loop pass, so the real frame time depends on the frame rate. An engine running at a fixed 60 Hz should treat each period as "first tick after period ms".
