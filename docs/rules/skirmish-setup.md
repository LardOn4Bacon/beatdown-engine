# Skirmish (multiplayer-map) setup: gangs, win/loss, what the lobby changes

Behaviour only, from beatdown.exe (image base 0x400000). Function VAs are given for each rule, guesses are labelled. Companion pages: [ai.md](ai.md) (gang AI), [m1-notes.md](m1-notes.md) (single-player flag), [../formats/map-objects.md](../formats/map-objects.md) (records and settings block).

## 0. Short answers

1. **No gang 0-3 is computer-run in a multiplayer map. Ever.** The mp path never sets the `+0x2c` flag for gangs 0-3. The only gang it sets is gang 4 (the neutrals: pedestrians, cops, and so on), and only the session host runs their AI. Every red/yellow/blue/green gang that exists is a human. The original has **no computer opponents** in skirmish. Single player (`0x403130`) is the opposite: it sets the flag for gangs 1-4.
2. **Yes, you lose when your own gang is wiped. Yes, the match ends when you are the last one standing.** Win/loss is checked by `0x4132c0` every 4000 ms of game time, locally on each machine. There are **no alliances or teams**.
3. **The lobby changes almost nothing per gang.** Start money, start units, hp and ammo are exactly what the map records say. The lobby only (a) picks the map, (b) deletes the units of gangs with no human, and (c) rewrites the "must kill" list. There are no setup options and nothing in beatdown.cfg.

## 1. How a skirmish is built (sequence)

| step | function | what it does |
|---|---|---|
| map picker | `0x405410` (called with 2) | lists `maps\mp*.map` (up to 65 names, each under 20 chars) so **any `mp*.map` file in the maps folder is offered**. The host's default is `maps/mp1.map` (`0x41c100`). The choice goes to the lobby state (below) and is copied to the other players. |
| lobby | `0x41cee0` (screen), `0x41b310` (runner) | players join a DirectPlay session. The screen loads the chosen map to preview it. The **start button needs at least 2 players** (session player count > 1). |
| ready handshake | `0x419420` | each joiner sends "ready" (message 0x665). The host marks itself ready and, once every player is ready, sends "go" (0x666). A joiner waits up to 3 s per try and gives up after 5 tries. |
| start | `0x41b310` | sets the mp-game flag (`0x44922c`) to 1, calls `0x419390` (host only: closes the session to new joins and sends a start notice that joiners receive as message 0x664), then `0x41b4b0`. |
| per-gang setup | `0x41b4b0` | clears the gang block, loads the map (`0x416db0`, the same loader as single player), then does the two rewrites in sections 3 and 4. |

Session facts: the session allows **4 players** (max-players field set to 4 in the host code at `0x419090` and `0x41a910`; session flags 0x44 = migrate-host + keep-alive, plus join-disabled once started). The lobby state is a small table replicated to everyone: five player ids, five 33-byte name strings, the map path. There is no per-player option field in it.

## 2. Which gang is whose (the human count)

- A player's gang is **join order**. `0x418fe0` gives a joining player the first free slot in the table of player ids (slot 0 = the host). The table is indexed by gang: slot 0 red, 1 yellow, 2 blue, 3 green. The local gang index (`0x44922b`) is that slot. The lobby has **no colour or team picker** (only scroll, start, cancel and chat-style controls were found in `0x41cee0`).
- The host is always red. Joiners get the next free slot, so after someone leaves the next joiner can take the hole. **Confirmed for the hole case:** a player who leaves the lobby has his table slot set to 0 (`0x419680`, message 5), and `0x418fe0` scans slots 0-4 for the first 0, so the next joiner takes the freed slot and its gang colour. This only matters in the lobby: the host closes the session to new joins when the game starts (`0x419390`).
- The player count (`0x44901d`) goes up in `0x418fe0` and down when a player leaves (`0x419680`, `0x41a910`).
- Gang slots in the record array are fixed by slot number: records 0-31 are gang 0, 32-63 gang 1, 64-95 gang 2, 96-127 gang 3, 128-215 gang 4 (neutral). All seven mp maps follow this (checked, section 6).

## 3. Gangs with no human are deleted (`0x41b4b0`)

After the map loads, for each of gangs 0-3:

- If no player occupies that slot, **all 32 of its record slots are freed** (state 0xfe, the "unused" marker) and its members-ever (`+0x16`) and members-alive (`+0x20`) counters are set to 0. So a 2-player game on a 4-gang map is a 2-gang game: the other two armies are simply not there. The freeing runs whether or not the eliminate flag is on, the counter zeroing only when it is on (all mp maps have it on).
- Neutral records (slots 128+) are never freed.

So the number of gangs on the field = number of humans = 2 to 4. The map's own unit count per gang is the starting force. Nothing scales with player count.

## 4. The win/loss rule (`0x4132c0`)

`0x4132c0` is called from the main loop in both single and multiplayer. Each machine runs it for **its own** gang only (gang `0x44922b`) and decides its own result. The check body runs once per 4000 ms of game time. In order:

1. **Reach-cell objective** (every update, not every 4 s): a map-settings objective that the mp maps do not use (their reach cell is 0).
2. **Own gang wiped = loss.** If the local gang's members-alive counter is 0, the local won-flag is cleared and the mission-end state (0xb) is set. This is checked first, every 4 s.
3. **Eliminate rule** (settings eliminate flag on, which every mp map has). Count the gangs that are *not must-kill* or have alive = 0. If that count reaches 4, the local player **wins** (won flag = 1, state 0xb). For mp this means: **every other human gang has alive = 0**.
4. Kill-target, kill-two-targets and protect-unit objectives (settings bytes 6, 8, 0x10, 0x12). Not used by any mp map (all zero in the files), so they do not apply to skirmish.
5. **Last human standing:** if the mp-game flag is set and the session player count is below 2, the local player **wins**. This is the rule that ends the game when everyone else disconnects or quits.

Which must-kill list is used in mp? **Not the map's.** `0x41b4b0` overwrites the four must-kill bytes after loading (when the eliminate flag is on): 0 for the local gang, 1 for every other gang that has a human, 0 for gangs with no human. So:

- mp1-mp6 ship with all four gangs must-kill. mpdthbowl ships with red not must-kill (it was written so red is never a target). Both are overwritten, so the shipped bytes do not matter in skirmish, only that the eliminate flag is 1.
- The local gang is never in its own must-kill list, so a player does not need to kill himself and his own wipe is the separate loss in step 2.
- Neutrals are never must-kill (the list has only 4 entries). Killing every pedestrian is not needed and does not matter.

Answers to the specific questions:

- **Do you lose when your gang is wiped?** Yes, step 2, within 4 s. Step 2 only clears the won flag and sets the end state. If the last opponent is also dead at that same check, step 3 runs right after and sets the won flag again, so a mutual wipe reads as a **win**. **Confirmed:** the mp end path `0x4142a0` reads the local gang's won flag and picks CD track 3 when it is 1 and track 4 otherwise, so the result shown follows the won flag. A mutual wipe inside one 4 s check is therefore a **win**.
- **Does the match end when one gang is left?** Yes for the survivor, step 3 (all others alive = 0). Players already wiped have ended their own match. Step 5 also ends it if the others have left the session.
- **What if a human disconnects mid-game?** The leave handler (`0x419680` message 5 and `0x41a910`) prints "<name> left the game", clears his player-table slot and lowers the player count. **It does not remove his units** (`0x41a8b0` only clears a pending-message list). His gang stays on the map, inert (not computer-run, no commands arrive), and its alive counter keeps counting, so with 3+ humans the others still have to kill it for the eliminate win, unless the count drops below 2. **Confirmed from the code:** the in-game leave handler `0x41a910` (message 5) finds the leaver's slot, calls `0x41a8b0`, prints the message, sets the slot to 0 and lowers the player count. `0x41a8b0` only marks and frees entries in a pending-message list. Nothing in that path touches the unit records or the gang's members counters, so his units stay on the map and keep counting.
- **Allied gangs?** None. The gang block and the record have no team or alliance field, the lobby has no team picker, `0x4132c0` has no ally test, and the hostility tests I read treat every different gang as an enemy (`0x421a00` checks "slot gang == unit owner" for friend, everything else is a target; `0x40cb20` compares owners the same way). Free-for-all only. (Guess for "no hidden ally rule anywhere": it is the absence of any such code in the functions above, confirm by a 2v2 test, which no data supports.)
- **Which function?** `0x4132c0`. Setup that feeds it: `0x41b4b0`.

## 5. The computer-run flag (`+0x2c`) in mp

Only two functions ever write `+0x2c` of the gang block (found by scanning every store to gang 0-4's `+0x2c` addresses `0x448d94`, `0x448dc8`, `0x448dfc`, `0x448e30`, `0x448e64`):

- `0x403130` (single-player campaign): sets gangs **1, 2, 3, 4** to 1 on exit of its mission loop. Gang 0 (the player) never. See m1-notes.md section 2.
- `0x41b310` (multiplayer menu runner): sets gang **4 only** to 1 on exit. Gangs 0-3 stay 0 (the block is zeroed by `0x41b4b0` and the lobby preview in `0x41cee0` before this).

Readers of the flag: `0x421c90` (per-unit loop) and `0x40cb20` (hit reaction). In `0x421c90`:

- a unit whose owner is the local gang is driven by local input (and its orders are broadcast);
- a unit of another gang with `+0x2c` = 0 is **not driven locally at all**, it only moves when network messages for it arrive (message ids 0x668-0x681 in `0x41a910`);
- a unit of a gang with `+0x2c` != 0 runs the gang AI (`0x421c20`) **only on the host** (`0x449227` is the "I am the session host" flag, despite the name looking like a network flag) or in single player. Clients get neutral behaviour through messages from the host.

So in a skirmish the only AI-run units are the neutrals, driven by the host. The hit-reaction (`0x40cb20`) and wanted-level / cop logic that single player runs for yellow, blue and green (ai.md) never runs for a human gang.

**What this means for an engine that adds computer opponents** (a design note, not a finding): the original gives no recipe. The closest faithful choice is to set the single-player flag on the gangs that have no human. They would then use ai.md section 3 as yellow does in M1, and the must-kill list should treat them as must-kill (section 4 rule: 1 for gangs "with a human", which here means "present"). The original's behaviour for this is unobservable. Mark as design, not decoded.

## 6. Check against the real mp maps

Gang counts and what each starts with, read with the map decoders (live records per owner; money is the sum of the record cash field; the settings eliminate flag is on in all seven):

| map | red / yellow / blue / green members | neutrals | cash per gang | must-kill in file |
|---|---|---|---|---|
| mp1 | 12 / 12 / 12 / 12 | 43 | 0 each | R Y B G |
| mp2 | 5 / 5 / 5 / 5 | 58 | 0 each | R Y B G |
| mp3 | 13 / 13 / 13 / 13 | 63 | 0 each | R Y B G |
| mp4 | 8 / 8 / 8 / 8 | 61 | 0 each | R Y B G |
| mp5 | 14 / 14 / 14 / 14 | 27 | 4000 (red), 3700 each (yellow, blue, green) | R Y B G |
| mp6 | 2 / 2 / 2 / 2 | 42 | 1500 each | R Y B G |
| mpdthbowl | 10 / 10 / 10 / 10 | none | 0 each | Y B G (red 0) |

- Every mp map has all four gangs and every gang owns exactly the record slots its number says (0-31, 32-63, 64-95, 96-127), so section 3's `slot >> 5` freeing is exact for all seven.
- All gangs on a map are the same size and the same unit mix. mp5 and mp6 are the only maps with starting cash, and mp5 gives red 300 more than the others (a map quirk, not a rule). Nothing else is different per gang, so there is no handicap code to find and none was.
- mpdthbowl has **no neutrals at all**, so no cops and no pedestrians. That is why the engine sees "3 passive gangs": in the original those gangs are three other humans. With 2 humans there is exactly one opponent gang.
- mp-map settings bytes for kill-target, protect and reach are all 0, so section 4 rules 1 and 4 are inert on every shipped mp map.

## 7. Per-gang setup the mp path changes (summary for question 3)

| thing | changed by the mp path? |
|---|---|
| starting money | **No.** Straight from the records (map loader `0x416db0`, same as single player). |
| starting units, hp, ammo | **No**, except gangs with no human lose all their units (section 3). |
| number of gangs | Yes: = number of humans (2-4). |
| computer-run gangs | None (section 5). |
| alliances / teams | None exist. |
| colour / start slot | Join order, host = red (section 2). Not selectable. |
| cd track, day/night | From the map settings like single player. No lobby override found. |
| setup-screen options | None found besides map choice. The screen has no sliders or toggles for money, units, speed, or AI. |
| beatdown.cfg | Not read by the mp path. It holds only DisplayFPS and Campaign (see formats/cfg.md). |

## 8. How this was proven, and open guesses

Proven by reading the decompile of `0x41b4b0`, `0x41b310`, `0x41cee0`, `0x4132c0`, `0x418fe0`, `0x419090`, `0x419420`, `0x419680`, `0x41a8b0`, `0x41a910`, `0x421a00`, `0x421c90`, `0x405410`, and by scanning the whole image for stores to the five `+0x2c` addresses (only `0x403130` and `0x41b310` write them). The map table in section 6 comes from the repo decoders run on the seven real files. Nothing was run in the original game (no Windows box, no DirectPlay), so the multi-player behaviours are read, not observed.

Open guesses, with what would confirm each:

- Resolved: hole refill, leaver's units staying, mutual wipe = win (sections 2 and 4).
- The 5th table entry (index 4): **still a guess, narrowed.** The session's max-players field is 4 (`0x419090`, `0x41a910`, `0x41c100`), and DirectPlay refuses joins past that, so normally only slots 0-3 are filled. But the host's join handler `0x418fe0` and the leaver scan in `0x419680` loop over 5 entries, and the in-game leave scan in `0x41a910` loops over 4. If a 5th player ever got in, he would get table entry 4, which is the neutral slot range, and the mp setup `0x41b4b0` would treat him as a gang. Nothing in the game files can show whether DirectPlay ever lets that happen. Confirm with a 5-client join attempt.
- "No alliance code anywhere": based on the functions listed. Confirm by a full xref of the owner byte compared against another owner byte (a few hundred sites), not done.
- Single-player quick-start paths into a mission (m1-notes.md guess) are not part of this page.
