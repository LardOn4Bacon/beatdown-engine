# Mission 1 ("Terminate Wannabes"): what the rules give the player

Behaviour only. Everything here follows from the other docs/rules pages plus M1's own records. It answers one question: does the engine miss something the player really has on M1? Short answer: **no, the player has nothing extra.** M1 is hard by design, and it gets easier mainly through six rules that are easy to miss (section 6). Function VAs are given for each rule; guesses are labelled.

## 1. Who is on the map

| gang | members | types | hp (record, = max hp) |
|---|---|---|---|
| red (player, owner 0) | 3 | 2 x Thug (type 7), 1 x Pipeguy (type 8) | 110, 120 and 120 |
| yellow (owner 1) | 7 | 4 x Thug, 2 x Pipeguy, 1 x Gunman (type 9) | Thugs 80, 80, 70 and 50. Pipeguys 80 and 65. Gunman 70 |
| neutrals | 4 pedestrians (two of type 11, one each of types 12 and 13), 1 cop (type 16) | | pedestrians 50-60, cop 300 |

- **Hit points come from the record, not the type table.** The map loader (`0x416db0`) copies the 164-byte records as they are, so a unit's hp and max hp are the record's `+0x36` and `+0x38`. The table's `max_hp` (units.md) applies only to units spawned later (`0x412210`, recruits). On M1 the player's units have **10 hp more** than the table says (110/120/120 against 100/110/110). Every yellow has **less** than its table value (the table says Thug 100, Pipeguy 110, Gunman 130). Total yellow hp is 495, and with table values it would be 750.
- Ammo (record `+0x2c`) is 0 for every unit on M1 except the cop (100). That map-objects field was marked "unknown": it is the ammo byte (units.md). The yellow Gunman has no ammo on the file, and it does not matter, because the gang AI sets ammo to 20 each time it picks a target and to 60 when hit (`0x421a00`, `0x40cb20`).
- Cash on the file: red 100, 50 and 40 (190 in all). Yellow 25 (one Thug) and 100 (one Pipeguy), the rest 0. The cop has 100.
- Every unit starts idle (state 0, no order). The red crew is the only unit group that is not computer-run (section 2).

## 2. Is yellow computer-run on M1? Yes (and where that flag comes from)

The gang block's `+0x2c` flag ("computer-run") is set by the campaign start-up code, **not** read from the map. When the single-player briefing screen (`0x404c60`, which loads the map) returns to `0x403130`, that function sets the flag to 1 for gangs 1, 2, 3 and 4, and never for gang 0 (the local player's slot, which `0x404c60` has zeroed with the rest of the block before loading). Nothing later clears it in single player. The multiplayer start-up (`0x41b4b0`, `0x41cee0`) builds its own gang block and is a separate path. This settles the open guess in economy.md and ai.md. **Guess left:** quick-start or other menu paths into a mission may differ. Confirm by finding every caller of the map loader in a single-player flow.

So on M1 all seven yellows run the gang AI of [ai.md](ai.md) section 3, from the first update.

## 3. How yellow aggro works at the start

- **On sight, from tick 1, not on provocation.** Every update, a yellow with no order scans slots 0-127 in slot order and picks the **first** enemy within **350 px** (about 10.6 cells) with a clear line of sight (`0x421a00`). A yellow that sees a red picks a target immediately, and a yellow with a mate that is already fighting within 198 px joins that mate's target when it sees nothing itself.
- **The first red in slot order is picked, not the nearest.** So whenever the player's slot-0 Thug is in sight, every yellow that sees anyone goes for it. The other two reds are picked only when slot 0 is out of range or out of sight, or dead.
- **Melee yellows chase from 350 px.** The order handler (`0x401df0`) uses 350 px for every class, including melee. They walk to a cell next to the target and strike. They give up an order after 10 failed re-paths (combat.md section 2.4).
- Retaliation: a yellow that is hit sets its ammo to 60 and turns on its attacker (`0x40cb20`).
- **Nothing is awake or asleep. There is no "alert" state or group alarm** beyond the two rules above (350 px sight, and mates within 198 px).
- **Layout on the file** (cells, 33 px each): the nearest yellow is about 39 cells from the red start, so at tick 1 nothing is in sight. The yellows sit in two groups of three plus one patroller, at least 233 px (about 7 cells) between the groups, with the yellows' own house between them (**guess** that it blocks sight; confirm with the line-of-sight test `0x420a60` on the real tiles):
  - group A: one Thug, one Pipeguy and one Thug, all within 231 px of each other;
  - group B: one Pipeguy, the Gunman and one Thug, all within 147 px of at least one mate;
  - the patroller (a Thug) has a 5-waypoint route that ends next to the player's start (its last waypoint is about 10 cells from the red crew). It waits at each waypoint (15, 10 and 13 s on the way, so the trip takes about a minute and the patroller arrives alone).
  - The other routes are short shuffles near each group's start.
  So a force that stays at the start meets the **patroller alone first**. Reaching groups A and B means walking to them. A and B can see each other only if the line of sight between them is clear (`0x420a60`; sight walls come from the tile flags, see pathing.md section 1).
- The cop walks a long loop around the map (7 s waits). It only cuffs a gang member who stands inside a kind-5 building rectangle (ai.md section 5), so going into a house is a risk for the reds. Kind 5 is confirmed as the cop trespass zone (ai.md section 5). The yellows' own house is the one rectangle on M1 that is not kind 5, so the cop search ignores anyone inside it.

## 4. Win and lose

- **Win:** the mission's eliminate flag is set for yellow only (settings block bytes `0x00` and `0x03`; kill-count mode, protect and reach-cell settings are all off). The check is `0x4132c0`, run once per 4 s of game time. It wins when the yellow gang's alive counter (gang block `+0x20`, 7 at load, minus one per death at `0x40edc0`) is below 1. **All 7 yellows must die.** Cuffed or fleeing yellows still count as alive. Pedestrians and the cop never count.
- **Lose:** the same check sets "lost" when the red alive counter is 0. Because both are tested on the same 4 s tick and the win test runs after the loss test, **a mutual wipe inside one 4 s window is a win** (the loss flag is overwritten by the win, `0x4132c0`). **Guess:** the same-tick overlap is rare in play.
- The mission screen appears up to 4 s after the last yellow falls.
- No triggers, no reinforcements, no timers, no spawns on M1.

## 5. What the player can buy or get on M1: nothing

- Shops: M1 has none. The spend routines are tied to neutral types that M1 does not contain: ammo clerk (type 17) and chemist (type 15), confirmed in units.md; type 10 is not a shop, hooker (type 14) and The Don (type 1). The only neutrals are the four pedestrians (types 11-13) and one cop. So **no ammo, no candy (NOPAIN, CRAZZ, HEAL V and X), no recruits** (only leaders, types 0-2, get the recruit button, and the reds are Thug and Pipeguy). The 190 starting cash can only be moved between the reds ($20 a click, economy.md).
- Mugging pedestrians yields cash but there is nothing to buy it with. It also reports crime 1 and a cop will cuff the mugger.
- Healing: **none.** Gang members do not regenerate (`0x421c90` has no regeneration; only neutrals and cops regenerate, `0x4217e0`, `0x421630`). There is no hospital rule. Candy is the only healing, and M1 has no chemist.
- Reinforcements: none, and there is no hooker or Don flow.
- Melee units have no line-of-sight advantage to use, because all three reds are melee class 7. Yellow's Gunman has the range advantage: its bullet is 350 px long, so it hits from up to about 10 cells away with no range check apart from the AI's 350 px sight rule (combat.md section 3), and each hit on a red does 12 (20 - 8 defense).

## 6. What the player has that is easy to miss

1. **Re-clicking restarts the swing.** A player order sets the cycle back to frame 0, and it is accepted again as soon as the class's stop frame has cleared the attack flag (melee: frame 3, the strike frame). Clicking every few hundred ms makes a melee unit strike about every 4 think ticks instead of every 8 (combat.md section 2.1). The yellow AI never does this: it waits out all 8 frames.
2. **Idle units hit by an enemy hit back by themselves, once.** A red that is idle when a yellow hits it starts one swing at that yellow (`0x40cb20`, `0x40e750`). So reds in a melee are not idle just because the player stopped clicking, but retaliation alone is not enough to win (section 7).
3. **A single click orders the whole selection**, each member on the same target cell (combat.md section 2.4).
4. **Hit points come from the record** (section 1). Using the table's 100/110/130 for the yellows makes them about 50% tougher than they are, and the reds 10 hp weaker.
5. **Yellows are not all aggro at once** (section 3): two groups of three and a patroller that arrives alone.
6. **Line of sight limits aggro.** Walls with the sight bit (pathing.md section 1) block both the 350 px pick and bullets, so a group around a corner is not yet part of the fight.

## 7. Rough simulation (numbers, not a spec)

A small simulation of the spec rules was run (5 ms ticks, open ground, no walls or line-of-sight limits, simple walking, no cop, no pedestrians; it is **not** committed, and its numbers are rough). Reds are Thug 110, Thug 120, Pipeguy 120; yellows are the table in section 1; every swing is one hit with no randomness. "Click policy" is how often the player re-orders idle reds.

| situation (everyone already in contact at t = 0) | one click per cycle | re-click every 300 ms | every 150 ms | no clicks (retaliation only) |
|---|---|---|---|---|
| all 7 yellows at once | reds wiped, 2 yellows dead | wiped, 2 dead | wiped, 3 dead | wiped, 0 dead |
| group A (3) | win, 2 reds alive (72 and 120 hp) | win, 2 reds alive (96 and 120) | win, 3 reds alive (2, 108 and 120) | wiped |
| group B (3, incl. Gunman) | win, 2 reds alive (48 and 120) | win, 2 alive (90 and 120) | win, 2 alive (120 and 120) | wiped |
| one Pipeguy | win, 3 reds alive | win, 3 alive | win, 3 alive | win, 2 alive |

Fighting the 7 in sequence with the hp carried over (no healing exists):

| order of fights | one click per cycle | re-click every 300 ms | every 150 ms |
|---|---|---|---|
| patroller, then one yellow at a time (7 fights) | won, 1 red left (18 hp) | won, 1 red left (72 hp) | won, 1 red left (84 hp) |
| patroller, group A, then group B | lost | lost | won, 1 red left (18 hp) |
| patroller, then pairs | lost | lost | won, 1 red left (72 hp) |

So by the rules **M1 cannot be won by fighting all seven yellows together** (even at best, 3 of 7 die), and it can be won by pulling them one at a time or two at a time with fast re-clicking, ending with one or two reds alive and no healing. A win that kills 5 of 7 and loses all three reds, as the engine reports, is consistent with these rules. **It is not a balance bug in the engine.** It is a puzzle by design. The reds have to pull the yellows apart, using walls and sight lines, and the player is expected to lose members.

**Guesses and limits of the simulation:** open ground (real walls and sight lines help a pulling player); simple greedy walking (real paths are slower and bump); the AI's first-in-slot-order pick makes the slot-0 red absorb most damage, so in play the player can swap who is in front; no cop or pedestrian effects; click timing is idealised. The key claim (a re-click restarts the swing) is confirmed from the code, see combat.md section 2.1.

## 8. Checked: stats for every type present on M1

units.md section 3 and combat.md give class, think period, walk step, defense, attack, max hp and cash cap for types 7, 8, 9 (gangs), 11, 12, 13 (pedestrians) and 16 (cop). Combat.md section 4 and economy.md section 4 fully specify the bonus terms:

- melee: `atk + attacker attack bonus - target table defense - target defense bonus`, and 2 if that is below 1;
- bullets: the same, with a minimum of 1;
- fire bomb centre `atk + 10 - bonus`, splash `atk - bonus`, flame `atk - bonus` (table defense ignored);
- the attack bonus is +2 per CRAZZ dose (up to 6) and the defense bonus is +1 per NOPAIN dose (up to 7). Both are zero on M1 because there is nowhere to buy them.

M1 itself needs no other rule. The only values missing from the specs before this page were where the computer-run flag is set (section 2) and which hp the placed units use (section 1).
