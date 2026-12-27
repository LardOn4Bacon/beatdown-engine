# Skirmish computer opponents (not original behaviour)

This page is a design note for the engine. It is **not** decoded from `beatdown.exe`. The original rules are in [../rules/skirmish-setup.md](../rules/skirmish-setup.md) and [../rules/ai.md](../rules/ai.md).

## Why this exists

Jhmaal, 2026-12-13: "both: ai opponents now, network multiplayer after v1."

Section 0 of skirmish-setup.md is explicit: no gang 0-3 is computer-run on a multiplayer map. The lobby deletes every gang that has no human. The only AI flag the mp path sets is gang 4 (neutrals), on the host. There are no computer opponents, no alliances, and no setup sliders.

A single-device game cannot fill those slots with other humans. Network multiplayer is deferred. Until then, the engine keeps the decoded setup and win/loss rules, and fills the gangs a human is not using with computer opponents. Section 5 of skirmish-setup.md already says that an engine which adds computer opponents has no original recipe, and that the closest choice is to set the single-player computer-run flag and treat those gangs as present for the must-kill list. That is what this page does, and it is marked as design.

`--skirmish-opponents 0` does not use this page. It deletes the empty gangs the way section 3 describes. Fewer than two sides then wins on the 4000 ms check (section 4 step 5).

## What stays faithful

Cited in the setup code from skirmish-setup.md:

- Per-gang money, units, hp and ammo are copied from the map records. Nothing scales them (sections 3 and 7).
- Record slots are 0-31, 32-63, 64-95, 96-127, and 128-215 (section 2).
- The local player is gang 0, red (section 2).
- A gang that is not in the match has its 32 slots freed (state `0xFE`). Members-ever and members-alive are zeroed when the eliminate flag is on (section 3).
- Gang 4 is computer-run (section 5).
- Must-kill is rewritten when eliminate is on: 0 for the local gang, 1 for every other occupied gang, 0 for an empty slot (section 4). Neutrals are not on that list.
- Win and loss are checked every 4000 ms of game time, for the local gang only (section 4, `0x4132c0`):
  1. Own gang alive = 0 is a loss.
  2. Eliminate: every other must-kill gang at alive = 0 is a win. A mutual wipe in that same check is a win, because the loss is written first and the eliminate result overwrites it.
  3. Session sides below 2 is a win (step 5). Computer gangs count as occupied sides, so this fires for `--skirmish-opponents 0` and not for a match that still has a computer gang.
- There is no alliance or team field.

Combat (ranges, damage, ammo, projectiles, melee) is unchanged. Computer gangs call the same gang AI as a campaign gang whose `+0x2c` flag is set (ai.md section 3).

## What is added

`SkirmishAiVariance` (src/engine/skirmish.cpp) runs only when a skirmish has a computer gang. Campaign ticks never enter it. It does not call the campaign idle-pause generator (`Playfield`'s `rand()`, the `max(0, pause - rand 0..32767)` pause in units.md and ai.md section 8). That generator still starts at seed 1 for a campaign, so existing campaign runs stay bit-for-bit the same.

The variance stream is a second copy of the same LCG, seeded from one session seed:

- Personalities are drawn once before the first tick. Each computer gang gets a weight from 0 to 100. 50 and above is aggressive, below that is defensive.
- Idle: an opening pause before the first order, and an extra wait on top of a route's record wait. Defensive weights wait longer.
- Target re-pick: occasionally, among targets the ai.md scan already accepted (other living gang members in range with a clear line). Aggressive weight prefers the first slot, which is the campaign choice. Defensive weight prefers a later slot. The scan rules are not replaced.
- Attack and regroup timing are jittered. The decision is delayed. Range, line of sight, ammo refill, and the 10-repath limit are the original ones.
- `--skirmish-predict` / the menu row scales how large those rolls are: `STEADY`, `MIXED` (default), `WILD`.

All of those rolls come from the session seed. The seed is logged (`skirmish seed=N`). `--seed N` fixes it, including 0. With no `--seed`, the seed is taken from the clock. The same seed produces the same decision log. A different seed produces different personality and timing rolls.

`--ai-player` sets the computer-run flag on gang 0 as well, so a headless sim can play both sides. Gang 0 is still the local gang for the win/loss check. This flag is not on the menu.

The skirmish menu adds three rows to the existing list, moved with the d-pad or the left stick and confirmed with A, the same as the other menus. B leaves the menu. Opponents is 1, 2 or 3. The default is however many of gangs 1-3 the selected map actually occupies. Predictability is the three settings above. Difficulty is `EASY`, `NORMAL` (default), or `HARD`. Left and right change it, and A steps it forward, the same as an options row. The last choice is written to the settings file (`skirmish_difficulty=easy|normal|hard`) the way music volume is. None of these rows exist in the original lobby (skirmish-setup.md section 7).

`--skirmish-difficulty` overrides the menu for that run, including a run started by `--menu-script`. `HARD` is the behaviour from before the setting existed. `NORMAL` is what a menu uses when the settings file has no key.

## Headless

```text
beatdown --data DIR --mission maps/mpX.map --skirmish-opponents N --seed S --headless --sim-ticks T
beatdown --data DIR --mission maps/mpX.map --ai-player --skirmish-opponents 1 --seed S --headless --sim-ticks T
```

`--mission` must be an `mp*.map`. The same flags on a campaign mission are ignored and the campaign seed stays 1. `--skirmish-opponents 0` is the spec path and ends WIN at the first 4000 ms check when the player gang is still alive.

`--seed`, `--skirmish-opponents`, `--skirmish-predict`, `--skirmish-difficulty`, and `--ai-player` are also accepted with `--menu-script`. They apply when that script starts an mp map, the same way they apply to `--mission`. A campaign start from the script ignores them. Without either `--mission` or `--menu-script` the flags are an error, so a menu run can be repeated with `--seed`. `--sim-ticks` is accepted with `--menu-script` as well, so the match the script starts can run for a fixed number of steps.

```text
beatdown --data DIR --menu-script FILE --seed S --skirmish-opponents N --skirmish-difficulty hard --headless --sim-ticks T
```

## Seek (engine deviation)

Nothing in docs/rules describes this. The campaign gang AI only acquires a target within 350 px (310 for Illinator) with line of sight, and with no order it follows a route (ai.md section 3). Shipped mp maps have no routes. Their gangs start 15 or more cells apart, about 495 px, so a computer member never sees an enemy and never walks. Autoplay stays at full counts. A fight that a script starts ends the same way: when the target dies the order drops, and the survivor stands.

Seek runs only for a skirmish computer member, including gang 0 when `--ai-player` is set. `VarianceUnit` is false on a campaign tick, so this function is not called, no seek roll is drawn, and the campaign idle-pause seed stays 1. A pinned campaign sim hash covers a rival inside 350 px, a rival on a route, and a rival with no route more than 500 px away.

When the member has no order, the existing scan found nobody, and the member has no route:

- The destination is the nearest living enemy member. If that enemy gang's centroid has a cheaper path, the member walks there instead. Cost is the existing A* cost (straight 2, diagonal 4). A path that does not reach is more expensive than any path that does. A tie keeps the member.
- The walk uses `PathToward`, the same pathfinder as a chase. Seek does not set order `0x12`. Range, line of sight, ammo, and the 10-repath limit are unchanged.
- The choice is not made every tick. Steady re-checks every 512 ms, mixed every 896 ms, wild every 1280 ms. A path that does not start is tried again after 240 ms.
- Once someone is inside the 350 px scan with a clear line, that scan takes over and the fight is the campaign one.

`SkirmishAiVariance` scales the timing from the same session seed:

| | steady | mixed | wild |
|---|---|---|---|
| aggressive (weight 50-100) | short hold, then the nearest enemy, no idle, no regroup, no re-pick | a longer hold, sometimes an idle, a regroup, or a later enemy | the longest of those, and the rolls are more common |
| defensive (weight 0-49) | holds on its start cell until an enemy is within 420 px, its alive count drops, or the hold ends (a few seconds, capped at 8 s) | the same, with a longer hold and some of the wild rolls | the longest hold, still capped at 8 s, then more idle and regroup |

A defensive gang that has left its start cell does not walk home to hold again. After a fight the long hold is not restarted. Wild and mixed may path once toward their own centroid (regroup) before the next hunt, and only when the gang still has another living member. Steady does not. Every roll is the session LCG, so one seed and one predictability produce one seek log, and the match ends without a human order.

## Difficulty (engine deviation)

Nothing in docs/rules/ describes a difficulty slider. Combat ranges, damage, ammo, money, and unit stats stay the values in docs/rules/. Difficulty only changes when a computer member waits, how many of them leave home, and which already-legal target they prefer. `HARD` runs the seek step above with the same rolls and the same logged numbers as before this setting. A campaign tick still never enters it.

The opening hold is where the grace period lives. The hard formula runs first, including its roll and its 8000 ms cap. Normal then takes that result times 2 and adds 12000 ms (cap 28000). Easy takes it times 3 and adds 28000 ms (cap 52000). The add is the grace: on a one-member gang it is the soonest that member can leave. Hard adds nothing, so a hard log does not contain `decide=grace`.

| knob | hard | normal | easy |
|---|---|---|---|
| opening hold | the formula above | ×2 + 12000 ms, cap 28000 | ×3 + 28000 ms, cap 52000 |
| seek re-check | 512 / 896 / 1280 ms | ×2 | ×3 |
| attack and regroup delay | formula, cap 480 ms | ×2, cap 960 | ×3, cap 1600 |
| route idle and the opening idle gate | formula | ×2 | ×3 |
| seek idle pause | formula, cap 1800 ms | ×2, cap 3600 | ×3, cap 5400 |
| aggro radius | 420 px | 280 px | 160 px |
| who leaves home | every member | about half, rotating every 8 s | about a third, rotating every 12 s |
| joining a mate's target | always | two slots in three | one slot in five |
| switching to the weakest unit | the repick stands | a repick that lands on the lowest hp stays on the scan's first target | the same |
| outnumbered | hunt | regroup when the largest enemy gang has at least twice our number, until someone is inside the aggro radius | regroup when any enemy gang is larger, same radius |

A gang of one is all committed, so the wave row does not change `mpfar`. The mate-target row does not either, because there is no second member to join. Those two are for a larger gang. The hold, the cadence, the delays, and the aggro radius are what stretch a one-member match.

## Late-match finish (engine deviation)

Outnumbered regroup and the home-guard wave can last forever when the other gang stands still. After a finish clock the same rolls still run, then the member hunts the nearest enemy and every living member is committed. The clocks sit after the easy opening hold (cap 52 s) and after the seed-21 `mpfar` easy match (about 56 s), and after the 8000-tick hard pin (128 s):

| difficulty | finish clock |
|---|---|
| easy | 64000 ms |
| normal | 48000 ms |
| hard | 160000 ms |

Hard does not regroup when outnumbered. Its clock only drops a late idle or a late re-pick so two remaining gangs close. A hard run that ends before 160 s, including the pinned 8000-tick hashes, stays the pre-change log.

Joining a mate and refusing the weakest target do not draw a random number. The repick chance is the hard chance, so a softer setting does not skip a roll the hard path would have taken. The same seed and the same predictability still produce one log per difficulty, and the hard log matches the log from before difficulty existed.
