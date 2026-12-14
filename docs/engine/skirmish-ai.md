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

The skirmish menu adds two rows to the existing list, moved with the d-pad or the left stick and confirmed with A, the same as the other menus. B leaves the menu. Opponents is 1, 2 or 3. The default is however many of gangs 1-3 the selected map actually occupies. Predictability is the three settings above. Neither row exists in the original lobby (skirmish-setup.md section 7).

## Headless

```text
beatdown --data DIR --mission maps/mpX.map --skirmish-opponents N --seed S --headless --sim-ticks T
beatdown --data DIR --mission maps/mpX.map --ai-player --skirmish-opponents 1 --seed S --headless --sim-ticks T
```

`--mission` must be an `mp*.map`. The same flags on a campaign mission are ignored and the campaign seed stays 1. `--skirmish-opponents 0` is the spec path and ends WIN at the first 4000 ms check when the player gang is still alive.
