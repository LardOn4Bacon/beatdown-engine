# Economy: cash, mugging, pimping, shops, recruiting, score

Status: decoded from `beatdown.exe`. Function VAs are given per rule. Unconfirmed items are marked **guess**.

## 1. Cash lives on units

There is no gang treasury. Every unit carries its own cash in record `+0x30` (u16), up to its own cap in record `+0x32`. The cap starts as the type's `cash_cap` ([units.md](units.md)) when the unit is spawned (`0x412210`). Every transfer below is clipped so the receiver never goes over its cap. Whatever doesn't fit stays with the giver.

The info panel shows the selected unit's cash (`0x415630`).

## 2. Gang block (per owner, 52 bytes at `0x448d68 + owner*0x34`)

Only the fields the rules use:

| off | type | meaning | written by |
|---|---|---|---|
| +0x00 | u16 | mission won (1). Set by the win/lose check (`0x4132c0`) | `0x4132c0` |
| +0x02..+0x08 | u16 x4 | kills of gang 0, 1, 2, 3 members | `0x40edc0` |
| +0x0a | u8 | cops killed | `0x40edc0` |
| +0x0b | u8 | pedestrians killed | `0x40edc0` |
| +0x0c | u16 | hookers killed | `0x40edc0` |
| +0x0e | u16 | cash looted from bodies | `0x422860`, `0x419e70` |
| +0x10 | u16 | cash mugged from living victims | same |
| +0x12 | u16 | cash handed over by hookers | `0x401810` |
| +0x16 | u16 | members ever: +1 for each member in the map at load (`0x416db0`), +1 per recruit (`0x412210`). Never goes down | |
| +0x20 | u16 | members alive. +1 per member at load (`0x416db0`), +1 per recruit (`0x4123e0`), -1 per death (`0x40edc0`) | |
| +0x2c | u16 | computer-controlled gang (non-zero = AI runs it) | `0x403130`: set to 1 for gangs 1-4 when a single-player mission starts, never for gang 0. Not read from the map (see [m1-notes.md](m1-notes.md)) |
| +0x2e | u16 | under attack, set to 1 on every hit | combat |
| +0x30 | u32 | under-attack expiry = hit time + 500 ms | combat |

## 3. Income

### Mugging (order 8, `0x422cf0`, then `0x422860`)

- The selected member must be within **56 px** (Euclid) of the victim, with line of sight and room in his wallet. If only one member is selected and he is farther than 56 px, he walks over first. With several selected, the first one in range and with room does it.
- If the victim is **alive**:
  1. The crime is reported to the cops (crime 1, see [ai.md](ai.md)).
  2. If `game_clock_ms % 100 < 40` **and** the mugger's hp is at least half his type's max hp, the victim fights back: it attacks the mugger, and no cash changes hands. Otherwise the victim runs to the nearest cop and the cash is taken.
  - Note: the half-hp test reads the mugger, not the victim. That is what the code does. **guess:** it was meant to be the victim.
- If the victim is **dead**, the cash is taken with no report.
- Cash taken = all of the victim's cash, clipped to the mugger's free room. It is credited to the local player's gang tally: looted (`+0x0e`) for a dead victim, mugged (`+0x10`) for a living one.
- A living victim's cash cap drops by 5 per mugging, but never below 15 ("a mugged pedestrian has less cash next time").
- Neutrals (slots 128-199) earn back +5 cash every 15 s up to their cap (`0x4217e0`).
- A victim whose cash marker is still showing (`+0x92`, about 0.6 s after the last payout) can't be mugged again until it ends.
- Who can be mugged: any unit with cash, alive or dead. Type 10 has cap 0 and never has cash. The ammo clerk is type 17, not type 10 (units.md), and the mug cursor is offered only for types 11-14 or a dead body (`0x412880`), so type 10 cannot be mugged either. What type 10 is remains a guess (units.md).

### Hookers and The Don (`0x401480`, `0x401810`)

- Johns (`0x4217e0`, `0x418680`): a neutral in slots 128-199 whose record `+0x26` picks a behaviour entry with byte 2 = 2 in the 8-entry table at `0x433f28` (in shipped maps, `+0x26` = 4) is a john. When he is idle and his waypoint wait is over, there is a 65% chance (`game_clock_ms % 100 > 34`) that he picks the nearest hooker (slots 170-189) who is alive and has an order below 10, and walks to her (his order becomes `0x0a`).
- The job (`0x401480`): when the john reaches the hooker, standing on her home cell (record `+0x68`) at the same position, she earns `50 + (game_clock_ms % 50)` cash (so $50-$99), clipped to her cap (1000). Both get busy orders: she about 17 s, he about 15 s.
- A hooker carrying cash walks to her target. Once within 66 px (`|dx| + |dy|`, rounded down to even), she hands over all her cash, clipped to the target's room, and the amount is added to the target gang's pimp tally (`+0x12`). Both face each other, a cash sound plays and the cash marker shows. If the target is more than 66 px away and she has no path, she gives up and rests 2 s (`0x401810`).
- Whom she pays (`0x4020a0`): when a job ends at her home cell (`0x401630`), the hooker looks for a living **The Don** (type 1) within **297 px** (9 cells, Euclid) among slots 0-128. If several qualify, the one with the highest slot wins, not the nearest. If she can path to him, he becomes her target (her order `0x0f`). Otherwise she goes back to her route. So a Don has to wait within 9 cells of a hotel to collect.

### Regeneration

Neutrals regain cash as above. Gang members never gain cash on their own.

## 4. Spending (all paid from the **selected unit's** carried cash)

### Ammo (`0x4127b0`, clicking an ammo clerk)

| price | gives | cap |
|---|---|---|
| $40 | +16 rounds | 128 for O.G. (type 0), 64 for everyone else. The last purchase is clipped to the cap |

Nothing is charged if the unit has under $40 or is already at or above the cap.

### Street candy (`0x412570`, the chemist menu)

| item | price | effect | limit |
|---|---|---|---|
| NOPAIN | $60 | defense bonus `+0x35` +1, max hp -6 (never below 1), hp +20 (**not** clipped to max hp) | bonus up to 7 |
| CRAZZ | $70 | attack bonus `+0x34` +2, max hp -8 (never below 1), hp +10 (not clipped) | bonus up to 6 (3 doses) |
| HEAL V | $100 | hp +50, clipped to max hp | none |
| HEAL X | $180 | hp +100, clipped to max hp | none |

- NOPAIN and CRAZZ take the money **before** checking the limit. A unit already at the limit pays and gets nothing.
- Each NOPAIN or CRAZZ dose also sets the candy sparkle (+0xa0) and makes it 20 ms faster (units.md).
- Every purchase, even a refused one, reports crime 6 to the cops: cuffed for 12 s if a cop is close (ai.md).

### Giving cash (`0x412b40`)

Each click moves $20 (or all the giver has, if less) from the selected member to the clicked member of the same gang, clipped to the receiver's room.

### Recruiting (`0x4123e0`)

Only leaders (types 0-2) get the recruit button. The new member appears on a free cell next to the leader (`0x41fd20`), in the gang's next free slot (32 per gang). The price comes out of the leader's own cash:

| recruit | type | price |
|---|---|---|
| Illinator | 3 | $600 |
| Cappa | 4 | $650 |
| Shorty | 5 | $700 |
| Shredda | 6 | $500 |
| Thug | 7 | $280 |
| Pipeguy | 8 | $350 |
| Gunman | 9 | $400 |

If the leader can't pay, or there is no free cell or slot, nothing happens. A recruit adds 1 to the gang's alive (`+0x20`) and members-ever (`+0x16`) counters. The new member starts with full hp, no cash and no ammo.

## 5. Score (`0x4076d0`)

For each gang that has ever had a member (`+0x16` != 0):

```
score = 500 x (members of other gangs killed)
      + 300 x cops killed
      + 200 x pedestrians killed
      + 200 x hookers killed
      - 250 x (members lost)           = 250 x (alive - members ever)
      + 100 x (members ever)
      +   5 x (looted + mugged + pimp cash)
```

Kills of the gang's own members aren't counted. In single player, the local gang's score is added to a running campaign total kept with the campaign data (`0x437a08`), but only if that gang won the mission (`+0x00` = 1).

## 6. Open guesses

- Whether other single-player paths into a mission (not the campaign menu) also set `+0x2c`. Confirm by listing every caller of the map loader `0x416db0`.
- The mugger-vs-victim half-hp test (section 3).
