# AI: gangs, cops, neutrals, routes

Status: decoded from `beatdown.exe`. Function VAs are given per rule. Unconfirmed items are marked **guess**. Distances are world pixels (33 per cell). "LOS" is the exe's line-of-sight test between two points (`0x420a60`).

AI decisions only run in single player or on the network host (`0x44922c` = network game, `0x449227` = host). Clients just mirror the host's messages.

## 1. Update loops

| loop | slots | what it does each pass |
|---|---|---|
| `0x421c90` | 0-127 gang members | death check, hit splash and cash marker timers, cuff release. Then the local player's members only move and attack. AI gang members also run the gang AI (section 3) |
| `0x4217e0` | 128-199 neutrals | death check, timers, regeneration (+5 hp and +5 cash every 15 s), routes, johns, orders |
| `0x421630` | 200-215 cops | death check, timers, regeneration (+5 hp every 5 s), cop search (section 4), routes |
| `0x40e260` | projectiles | see [combat.md](combat.md) |

## 2. Orders (record `+0x21`)

Separate from the animation state `+0x22`. Values seen:

| value | meaning | set by |
|---|---|---|
| 0 | none: free to follow the route | |
| `0x0a` | john walking to a hooker | `0x418680` |
| `0x0d`, `0x0e`, `0x0f` | hooker job flow (approach, busy, going to pay The Don) | `0x401320`, `0x401480`, `0x401630` |
| `0x11` | cop pursuing someone to cuff them | `0x4021a0`, `0x421310` |
| `0x12` | fighting a target (`+0x28`) | `0x401df0`, `0x421a00`, `0x40cb20` |
| `0x13` | fleeing to the nearest cop | `0x401f80` |
| `0x15` | cuffed. A countdown bubble shows seconds left (`0x41f640`) | `0x4021a0`, `0x401ad0` |

A unit with an order above `0x14` can't be given an attack (`0x40ca30`). A cuffed unit also stops at the end of its current step (`0x417e30`) and drops out of the selection. It is released when the time in `+0x84` passes (`0x421c90`).

## 3. Computer gangs

A gang is computer-run when its gang block `+0x2c` is non-zero (see economy.md). In a single-player mission every gang but the player's (gangs 1-4) is computer-run, set by `0x403130` once the briefing screen has loaded the map. Its members are skipped while cuffed.

### Idle: routes (`0x421c20`, `0x420dc0`)

With no order and no animation running, the member waits `wait[pos]` ms (record `+0x6c`, u16 per waypoint) since its timer `+0x3c`. Then it walks to the next waypoint (`+0x44`, u32 cell per waypoint, `+0x80` = count, `+0x40` = current index):

- `+0x81` = 0: loop. After the last waypoint it goes back to the first.
- `+0x81` = 1: ping-pong. `+0x41` holds the step (+1 or -1) and flips at either end.
- If the waypoint cell is occupied, it walks to the nearest free cell instead (`0x41fd20`).
- Neutrals use the same route code (`0x4217e0`).

This also settles two fields that map-objects.md listed as unknown: `+0x81` is loop vs. ping-pong, and `+0x41` is the ping-pong direction (1 in files).

### Picking a target (`0x421a00`, run whenever the member has no order)

It scans slots 0-127 in slot order:

1. Members of **other** gangs that are alive: the **first** one within **350 px** (310 for Illinator) with LOS becomes the target at once. Scan order decides, not distance.
2. Members of its **own** gang that are fighting (order `0x12`) and have a target: it remembers the nearest one within 198 px with LOS. This step is skipped when the frame rate is below 9 fps (`0x44936c` is the measured fps, `0x4148f0`).
3. If no enemy was seen but an engaged mate was, it takes over that mate's target.

Neutrals and cops are never picked. Cuffed enemies are not excluded.

On picking: ammo := 20, order `0x12`. If the member is mid-walk, it closes in using the 231 px / 53 px rule from combat.md (`0x40ca30`).

### Fighting (order `0x12`, `0x401df0`)

Each pass:

- target dead: drop the order;
- target within 350 px (310 for Illinator) with LOS, and not already attacking: ammo := 20, start an attack cycle;
- otherwise: path toward the target. After 11 tries it gives up and drops the order.

So computer gangs never run out of ammo and keep attacking until the target dies or gets away.

### When hit (`0x40cb20`)

If the attacker belongs to another owner, and the member isn't already attacking and isn't cuffed: ammo := 60, and unless it is already fighting it counterattacks (order `0x12`).

## 4. The local player's gang

No decision-making beyond orders (`0x421c90`). Exception: when hit while idle by another owner, a member counterattacks the attacker for one attack cycle (`0x40cb20` then `0x40e750`; on the network, only on the host).

## 5. Cops (type 16, slots 200-215)

### Crime reports (`0x4021a0`)

Some actions report a crime with a criminal, an optional victim and a crime code:

| code | crime | reported by | cuff time if caught on the spot |
|---|---|---|---|
| 1 | mugging a living victim | `0x422860` | 22 s |
| 2 | hitting a neutral or a cop (only when the attacker is a gang member) | `0x40cb20` | 28 s |
| 6 | buying street candy | `0x412570` | 12 s |

Handling:

1. Pick the cop: the nearest living cop (squared distance, among the 16 cop slots, `0x401f80`) to the criminal. If the victim is a cop, pick the nearest cop to the victim instead (not the victim himself).
2. If that cop already has an order above `0x10`, nothing happens.
3. If the cop is more than **528 px** (16 cells) from the criminal, nothing happens.
4. Otherwise a whistle sound plays. Then:
   - victim not a cop, cop within **66 px** with LOS: the criminal is cuffed at once for the time in the table (order `0x15`, end time in `+0x84`);
   - victim not a cop, farther away: the cop paths to the criminal (order `0x11`);
   - victim is a cop: the cop attacks the criminal (combat.md closing rule, order `0x12`).

### Pursuit (order `0x11`, `0x401ad0`)

Each pass: if the target is dead, drop the order. If the cop is within 66 px with LOS, the target is cuffed for **30 s**. Otherwise the cop repaths, and gives up after 9 tries.

### Cop fights (order `0x12`, `0x401ad0`)

Within **198 px** with LOS and not already attacking: ammo := 20, attack. Otherwise repath, and give up after 15 tries.

### Patrol search (`0x421310`)

There is one global timer: a search runs at most every **4 s**, and the first cop in slot order whose turn comes up after that does it. So the lowest-numbered free cop does almost every search.

The searching cop must be alive with an order below `0x11`. It looks at every cell within 6 cells on each axis and picks the nearest gang member (Euclid distance under 8.5 cells, in cells) that:

- isn't cuffed;
- belongs to another owner (cops are owner 4, so any gang);
- can be reached by a path;
- is standing inside a map rectangle of kind **5** (`0x421290`: the rect list at `0x4533f8` with kinds at `0x4537b8`). **Confirmed:** kind 5 is the only kind the exe ever reads. The kind array `0x4537b8` is referenced from one place in the whole image, inside `0x421290`, which returns true only when the point is inside an S rectangle whose kind is 5. Its only caller is the cop patrol search `0x421310`. So a kind-5 rectangle is exactly the area where a cop's search can pick a gang member, and no other code uses the kind. In the shipped maps the kind-5 rectangles hold pedestrians (types 11-13) and are the most common kind; the gang home rectangles are kinds 0-3 (one per gang), kind 6 holds the ammo clerks (type 17), and kind 4 holds pedestrians too. The manual's "going into a stranger's home" fits kind 5 being the ordinary houses, but that reading of the *name* is still a guess.

The found member becomes the cop's pursuit target (order `0x11`, a whistle sound).

### Other

- Cops regenerate 5 hp every 5 s up to 350 (units.md). Cops are class 2 (2-shot bursts) with attack 16 and defense 8.
- The manual's "if you shoot a cop, he will track you down" is crime 2 with a cop victim: the hit cop counterattacks if he is idle, and the nearest other cop also attacks.

## 6. Neutrals when hit (`0x40cb20`)

| victim | reaction |
|---|---|
| type 10 (any slot) | none |
| slots 170-199 (hookers, type 15) | flee to the nearest cop (order `0x13`). If the attacker is a gang member, report crime 2 |
| slots 132-169 (pedestrians) | if their order is above 10, nothing. Otherwise fight back if they can (`0x40ca30`; class 0 can't), else flee to the nearest cop. Then, if the attacker is a gang member, report crime 2 |
| cops, idle, attacker not cuffed | counterattack (order `0x12`) and report crime 2 |
| cops, busy or attacker cuffed | treated like a pedestrian |
| slots 128-131 (type 17) | handled like gang members (counterattack when idle). **guess:** rarely matters, since type 17 has 32000 hp and no attack sprites |

Mugging reactions are in [economy.md](economy.md): a 40% clock-based chance to fight back, otherwise flee to a cop and report crime 1.

## 7. Johns (`0x4217e0`, `0x418680`)

Neutrals whose record `+0x26` selects a behaviour entry with byte 2 = 2 (table of 8 x 4 bytes at `0x433f28`; in shipped maps that is `+0x26` = 4) visit hookers. After their route wait, with a 65% chance (`game_clock_ms % 100 > 34`), they walk to the nearest free hooker. See economy.md for the payout.

The other bytes of the `0x433f28` entries are not decoded. That answers part of map-objects.md's open `+0x26` question.

## 8. Randomness

The AI and the rules use two sources:

- `game_clock_ms % 100` (mugging fight-back 40%, john visit 65%) and `game_clock_ms % 50` (job pay);
- the C runtime `rand()` for idle pauses (units.md).

There is no random hit chance or damage.

## 9. Open guesses

- Map rect kind 5: resolved as the cop trespass zone (section 5). Still a guess: what the other kinds (0-4, 6, 7) were meant to be called. No code reads them, so only the map data hints at it (kinds 0-3 = gang homes, 6 = ammo shop).
- Whether single-player paths other than the campaign menu set the AI flag (gang `+0x2c`); see economy.md.
- Bytes 0, 1 and 3 of the `+0x26` behaviour entries.
- The hooker job order codes (`0x0d`-`0x0f`) are traced only far enough for the economy rules.
