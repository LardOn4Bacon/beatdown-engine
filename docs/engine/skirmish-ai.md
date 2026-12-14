# Single-device skirmish AI (not original behaviour)

This page is an engine choice. It is not how `beatdown.exe` plays a multiplayer map. The decoded rules are in [../rules/skirmish-setup.md](../rules/skirmish-setup.md) and [../rules/ai.md](../rules/ai.md).

Jhmaal, 2026-12-13: "both (ai now, network later)". A single-device skirmish has no DirectPlay session, so empty gangs would leave the player alone. The original deletes those gangs (skirmish-setup.md section 3) and never marks gangs 0-3 computer-run (section 5). This engine may keep them and run the campaign gang AI instead. Network play is not in this build.

## What still follows the spec

`PrepareSkirmishMap` is the `0x41b4b0` setup, cited in `src/engine/skirmish.cpp`:

- Record slots stay 0-31, 32-63, 64-95, 96-127, and 128-215 (section 2).
- Money, hp, and ammo of a kept record are the map's. Nothing rescales them.
- A gang that is not occupied is freed: state `0xFE`, and it is not counted. Neutrals are not freed (section 3).
- Gang 4 is computer-run (section 5, `0x41b310`).
- The local player is gang 0, red (section 2, the host slot). There is no alliance field (section 4).
- Win and loss are `0x4132c0` (`EvaluateSkirmish`), every 4000 ms of game time. Your gang at 0 alive is a loss. Every other occupied gang at 0 alive is a win. A mutual wipe in that same check is a win. Reach, when a map uses it, is every update.

Must-kill bytes are rewritten when the eliminate flag is on: 0 for gang 0, 1 for each occupied rival, 0 for a freed gang (section 4). Computer opponents count as occupied for that rule. They are not a team.

## The deviation

On the skirmish menu the player picks:

- **Opponents**, 1 to 3. The default is how many of gangs 1-3 the map already filled (3 on a 4-gang map). Left and right on the d-pad or the left stick change it. A steps it forward. B leaves the menu. 0 is not on the menu.
- **AI**, `steady`, `med`, or `wild`. This is predictability, not a change to damage, range, or ammo. `med` is the default. `wild` wanders further from the campaign AI.

`--skirmish-opponents 0` is the test path the menu hides. The session count is then 1. Section 4 step 5 wins the match on the next 4000 ms check (the original ends a session that drops below 2 players).

`--autoplay` (or `--ai-player`) also sets the computer-run flag on gang 0 so a headless match can reach the WIN or LOSE screen with no input. That flag is not set on the human in the original, and it is not set in a campaign mission.

## SkirmishAiVariance

`src/engine/skirmish.cpp`, class `SkirmishAiVariance`. Campaign fights never construct it. `Playfield::Reset` clears it, and the gang AI returns before any of these draws when it is empty, so existing campaign tests stay on the ai.md path.

The campaign gang AI's only randomness is the idle pause `max(0, pause - rand())` with `rand` in 0..32767 (ai.md section 8, pathing.md). That LCG is `Playfield`'s seed. Variance uses a second LCG started from the same session seed and does not consume the first, so the pause sequence for a given seed is the ai.md sequence. On top of that, for computer gangs in a skirmish only:

- an extra idle delay before a route step
- an occasional re-pick among targets the ai.md scan already accepted (not a new targeting rule)
- a delay before the attack cycle starts, and before a give-up becomes a regroup
- a per-gang weight from defensive to aggressive, chosen once at the start, which scales those delays and which way a re-pick leans

`steady` keeps the delays short and the weights near the middle. `wild` lengthens them and spreads the weights. Combat resolution (damage, projectiles, melee reach, ammo spent by a shot) is unchanged.

## Seed

One session seed covers both LCGs. It is logged as `skirmish seed=N`. `--seed N` fixes it. With no `--seed`, the seed is the clock in milliseconds. `--seed` on a campaign mission is ignored. The campaign sim seed stays the fixed script seed.

```text
beatdown --data DIR --mission maps/mpX.map --skirmish-opponents N --seed S \
  --autoplay --headless --sim-ticks T
```

`N` is 0-3. `0` is the solo test path above. `--ai-player` is the same switch as `--autoplay`.
