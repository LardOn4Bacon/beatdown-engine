# Audio and video: sound effects, CD music, movies

All numbers and behaviour come from `beatdown.exe` (image base `0x400000`) and from reading the disc and install. Function addresses (VAs) are given for each rule. Nothing here is audio, movie data or code: sounds are named by their `BEATDOWN.DAT` entry number and described in words and numbers only.

Sound entry numbers are container entry indexes (see [sprite-container.md](../formats/sprite-container.md) for the container).

## 1. Sound effects

### 1.1 Which entries are sounds

27 of the 66 container entries are RIFF WAVE files: **22 and 24-48 and 58**. Entry 23 is a picture, not a sound.

- Every file uses the plain 44-byte header: `fmt ` chunk of 16 bytes, then `data` straight after. Some files carry extra `LIST`, `smpl` or `cue ` chunks after the data. The exe ignores them. It never loops by loop points.
- Formats in the set: PCM 16-bit mono or stereo at 22050 Hz (most), 44100 Hz (entries 24, 28, 58), and three 8-bit files (30: 11025 Hz mono, 38: 22050 Hz mono, 41: 16000 Hz mono).
- **Entry 24 is never loaded.** No loader in the exe references it. **Guess:** it is a leftover. Nothing would confirm it short of the original's behaviour; no code path reaches it.

### 1.2 Engine inside the exe (what to reproduce, not copy)

| VA | what it does |
|---|---|
| `0x40c2d0` | creates DirectSound on the default device and sets cooperative level 3 (exclusive). On failure the game continues without any sound (it shows a one-line warning, `0x4106c0`) |
| `0x4106c0` | loads every in-game sound once at start-up from `BEATDOWN.DAT` (table in 1.3) |
| `0x402620`, `0x402cd0`, `0x407550` | load the four menu sounds (table in 1.5) when a menu screen opens. `0x402b70` and `0x403070` free them |
| `0x40c530` | load one sound: seek to the entry, read the 44-byte header, make a static buffer with pan, volume and frequency control, copy the samples in. Then it makes **N-1 duplicate buffers** of it. N is the "copies" column below |
| `0x40c4b0` | pick a buffer to play: the first copy that is not currently playing. If all copies are busy it takes copy 0, stops it and rewinds it. So a sound can overlap itself at most N times, and the N+1th trigger restarts the oldest-numbered copy |
| `0x40c7d0` | **positional play** (tile x, tile y). Sets pan, then volume, then plays once. Rules in 1.4 |
| `0x40c8f0` | **flat play**. Volume 0 (full), pan and loop flag taken from two arguments. Every in-game caller passes pan 0 and no loop |
| `0x40c940` | stop every copy of a sound and rewind it. `0x40c430` asks whether any copy is playing |

Playback never sets the sample rate (the buffers are created with frequency control, but nothing calls it). There is no master volume or music volume in the exe or in `beatdown.cfg`.

### 1.3 In-game sounds: event, entry, caller

"Pos" = positional (tile coordinates of the event). "Flat" = same volume and centre pan, played only on this machine. "Copies" = buffers per sound (max overlap).

| entry | length, format | copies | event | pos | caller VA(s) |
|---|---|---|---|---|---|
| 38 | 0.52 s, 8-bit mono. Loud first 0.1 s, then a fast decay | 2 | **pistol-style gunshot**, attack classes 1 and 2 (units.md): once per shot, class 1 at animation step 2, class 2 at steps 1 and 3 | pos, shooter's tile | `0x40d4b0` (class 1), `0x40d570` (class 2) |
| 39 | 0.72 s, mono. Near-flat loudness for 0.5 s, then a tail | 2 | **O.G. burst**, attack class 3: one sound at the start of the 3-shot burst (not one per shot) | pos | `0x40d690` |
| 41 | 1.08 s, 8-bit 16 kHz mono. Heavy start, long tail | 2 | **Shorty's single heavy shot**, attack class 4, played as the shot is made | pos | `0x40d370` |
| 36 | 1.0 s stereo. Steady for the whole length | 2 | **flame burst**, attack class 6 (Shredda): once when a burst starts, after the range check passes. Not repeated per flame frame | pos | `0x40d260` |
| 46 | 0.36 s mono. Short swell, quick fade | 2 | **swing / throw whoosh**: melee swing at animation step 2 (class 7) and the fire-bomb throw at step 3 (class 5, Illinator) | pos | `0x40d7e0`, `0x40d410` |
| 40 | 0.43 s stereo. Loud start, fades | 2 | **melee hit** when the attacker is type 7 or 8 (Thug, Pipeguy). Played at the victim's tile when the hit lands (animation step 3) | pos | `0x40d7e0` |
| 42 | 0.28 s stereo. Punchy | 2 | **melee hit** when the attacker is type 2 (Queen B). Same timing | pos | `0x40d7e0` |
| 35 | 1.0 s stereo. Swells, then decays | 2 | **fire bomb explosion**, played when the lobbed bomb lands, at the blast tile (the molotov/Illinator burst) | pos | `0x40dc00` |
| 34 | 1.55 s mono. All the energy is in the first 0.4 s | 2 | **death sound**, every type except the four in the next row | pos, dying unit's tile | `0x420f90` |
| 33 | 0.51 s mono | 2 | **death sound** for types 2, 5, 13 and 14 (units.md calls these the female characters) | pos | `0x420f90` |
| 32 | 0.12 s mono. Short click, bright | 2 | **empty-gun click**: the attack is cancelled for lack of ammo (units.md "needs ammo"). Local player's units only | flat | `0x40c9a0` |
| 31 | 0.54 s mono. Bright, uneven | 1 | **cash**: a mugging or looting payout (three variants of the take-cash routine), a hooker handing money over, and the same events replayed from network messages | flat for muggings, pos for the hooker and network cases | `0x422860`, `0x4229d0`, `0x422b70` (flat); `0x401810`, `0x419e70`, `0x419f90`, `0x41a1d0` (pos) |
| 48 | 1.78 s stereo. Steady, fades at the end | 1 | **cop whistle**: a cop spots a crime and starts pursuing (also the patrol search finding a target, and the copy sent over the network) | pos, cop's tile | `0x4021a0`, `0x421310`, `0x41a170` |
| 22 | 0.98 s stereo. Steady | 1 | **"your gang is under attack" alert**, played on the first frame the local gang's under-attack flag turns on (combat.md: set on every hit, lasts 500 ms). It does not replay while hits keep coming | flat | `0x415260` |
| 58 | 1.0 s stereo, 44.1 kHz | 1 | **recruit** a member (after the network message is sent, i.e. on success) | flat | `0x4123e0` |
| 47 | 0.46 s mono. Quiet, bright | 1 | **give cash** click (each $20 transfer) | flat | `0x412b40` |
| 37 | 0.60 s mono. Bright, two clicks | 2 | **ammo bought** at a clerk (on a successful purchase), and the **C key** press (change music track) | flat | `0x4127b0`, `0x412c20` |
| 28 | 0.65 s mono, 44.1 kHz. Swells then fades | 1 | **a panel slides open**: the chemist (candy) menu, opened by clicking a chemist in cursor mode 12, and the recruit menu, opened by the panel button (cursor mode 20). It plays only when that menu was not already open; closing the recruit menu is silent. Confirmed: mode 12 is set only for units in slots 190-199, the chemist slots (units.md), and mode 20 toggles menu state 2, which is the recruit menu (its item click calls the recruit routine `0x4123e0`) | flat | `0x411bd0` |
| 29 | 0.79 s mono. Low | 1 | candy bought: **NOPAIN** ($60). Plays only if the dose is under the limit (no sound when the unit pays but is capped) | flat | `0x412570` |
| 25 | 0.63 s stereo. Low, even | 1 | candy bought: **CRAZZ** ($70). Same limit rule | flat | `0x412570` |
| 26 | 0.34 s mono | 1 | candy bought: **HEAL V** ($100) | flat | `0x412570` |
| 27 | 0.52 s mono | 1 | candy bought: **HEAL X** ($180) | flat | `0x412570` |

Things that do **not** have a sound in the exe: bullet impacts, a miss, footsteps, selection or order acknowledgements, mission start, win or lose stings (the CD tracks cover those), a unit hit but not killed, and any melee hit by types 12, 13 and 17 (class 7 types other than 2, 7 and 8 play the swing sound only, `0x40d7e0`).

There is no looping sound in the game itself.

### 1.4 Positional rule (`0x40c7d0`)

The position is passed in **tiles** (pixel position divided by 33). Let `camX` and `camY` be the camera's top-left tile (`0x449404 / 33` and `0x449408 / 33`, set up in `0x414ad0` for 800x600 and `0x414d30` for 640x480).

- `dx = tileX - (camX + 12)` in 800x600, `camX + 9` in 640x480. That is the offset from the middle of the view, in tiles.
- `dy = tileY - camY`. The exe does **not** add half the view height. **Guess:** this is a slip in the original, the sound is centred on the top edge in y. A 640x480 and 800x600 test sound at the same tile would confirm it.
- Volume = `-30 x (|dx| + |dy|)` hundredths of a decibel, i.e. -0.3 dB per tile of Manhattan distance. If that is below -9999 (a distance sum of 334 or more) the sound is **not played at all**.
- Pan = `((dx - dy) / 2) x 100` hundredths of a decibel, clamped to -10000..10000 (the DirectSound range, negative = left). `dx - dy` is the horizontal offset on the isometric screen, so a sound off to the screen's right pans right. It reaches full pan at 200.
- Plays once, no loop, from the first free copy.

### 1.5 Menu sounds

Loaded when a menu screen opens (`0x402620`, `0x402cd0`, `0x407550`). The pairing with each screen is shared by every menu (`0x403500` title, `0x4041f0`, `0x404c60` briefing, `0x405410`, `0x406010`, `0x406b90`, `0x407860` score, `0x4084c0`, `0x408960`, and the multiplayer lobby screens `0x41b680`, `0x41c100`, `0x41cee0`).

| entry | copies | use |
|---|---|---|
| 30 | 1 | tiny 0.04 s 8-bit blip. **The only looped sound in the exe.** Played with the loop flag while the left mouse button is held over a menu button, and stopped with `0x40c940` as soon as it is released or the pointer leaves (`0x403500` at `0x403b7d`, `0x403c1b`; the other screens use the same pattern). Looped at the sample rate it is a buzz while the button is held. **Guess** on how it sounds: running the original would confirm it |
| 43 | 2 | screen or panel transition and button choice. Played when the title menu opens and when a button is chosen; the code waits for it to finish (`0x40c430`) before moving on in the title menu |
| 44 | 3 | short click or hover blip: played on pointer-over and on item click in lists and menus |
| 45 | 2 | typing: played once per character entered in a name or text field (it follows a string-length call) |

**Confirmed from the call sites** (every menu screen uses the same pattern: `0x403500` title, `0x4041f0`, `0x404c60`, `0x405410`, `0x406010`, `0x406b90`, `0x407860`, `0x4084c0`, `0x408960`, `0x41b680`, `0x41c100`, `0x41cee0`):

- **43** plays at the start of a screen's slide-in, and again at the moment a choice is made, just before the slide-out starts. After the slide-out the screen waits (`0x40c430`) until 43 has finished before it moves on.
- **44** plays when the slide-in animation has finished (the screen is now ready), and again when the slide-out animation has finished after a choice.

So 43 marks the start of a transition and 44 marks its end. Neither is a hover sound: no call of 43 or 44 is tied to the pointer moving over an item. The engine can play 43 when a menu starts sliding in or a choice is made, and 44 when a slide finishes.

## 2. CD music (Redbook tracks through MCI)

The disc has 15 tracks: track 1 is the data track, tracks 2-15 are audio. The exe asks MCI for the track count and uses track numbers directly. **Confirmed: the count is 15.** The disc's cue sheet (`BEATDOWN.CUE`, in the CD image) lists exactly tracks 01 to 15: track 01 is `MODE2/2352` (the data track) and tracks 02 to 15 are `AUDIO`. MCI numbers tracks the same way on a mixed-mode disc, so the track count MCI reports is 15. Approximate lengths from the disc's cue sheet, in seconds: 2 = 80.5, 3 = 201.7, 4 = 142.4, 5 = 301.3, 6 = 212.9, 7 = 151.7, 8 = 167.0, 9 = 259.8, 10 = 176.7, 11 = 380.4, 12 = 303.9, 13 = 232.1, 14 = 209.2, 15 = 218.3.

### 2.1 Which track plays when

| moment | track | VA of the call |
|---|---|---|
| start-up, after the three intro movies | **2** | `0x409160` |
| main menu, briefing and every other menu screen | whatever is already playing (track 2 from start-up or from the last return to the menu). There is no per-screen track | none |
| mission start (single player and multiplayer, and a loaded game) | the map's music value (3.), or a random game track if it is under 2 | `0x413f70`, `0x4143f0` |
| during a mission, key **C** | a new random game track (a click sound plays too) | `0x412c20` |
| during a mission, the track ends | the **same track restarts** about 1 second after it ends | `0x4134d0` (also `0x4135d0`, see 2.3) |
| mission won (the local player's result flag is 1) | **3** | `0x4142a0` |
| mission lost | **4** | `0x4142a0` |
| after the score screen back to the menu (single player and multiplayer) | stop, then **2** | `0x414630` state 10 and state 13 |
| exit | stop | `0x414630` state 6 |
| ending movie `nichodon.smk` | stop first, and nothing is started afterwards | `0x4025c0` |

- **Credits:** there is no credits screen and no credits track in the exe. **Guess:** none exists. Searching the exe for text or a screen route found nothing.
- **Briefing:** no track change. The briefing screen (`0x404c60`) plays whatever the menu was already playing. Track 2 runs once and ends: the menu screens do not restart it (see 2.3).
- Track 15 is never picked by the random rule (3.). It plays only if a map names it.
- The start-up check that the right disc is in the drive (`0x410b00`, `0x413d00`) also reads MCI. A native port does not need it.

### 2.2 MCI behaviour (`0x413dd0`, called with the track to play)

1. Open the CD device. Ask for the number of tracks N. **If N is below 5, nothing plays** and the "current track" is set to 0, which also disables restarts.
2. Choose the track (rule in 3.).
3. Ask for that track's length in milliseconds and store `now + length + 1000` as the restart time (`0x44946c`).
4. Play "from track T to track T+1", with a notify to the game window (the window ignores the notification), then close the device again at once.
5. `0x4137c0` is the stop: open, stop, close.

Each call switches tracks by simply starting the new play, without a stop first. **Guess:** closing the device right after the play does not stop the CD in Windows 98; the game depends on it. Running the original on a real or emulated CD drive would confirm it.

### 2.3 Looping

At the end of a track nothing happens by itself. A per-frame check does the restart: if the current track is non-zero and the game clock is past the stored restart time, call `0x413dd0` with the current track. A track number of 2 or more plays that same track, so **it repeats the same track forever with about a 1 second gap** until C is pressed or the mission ends. The check runs in:

- the in-game frame (`0x4134d0`), and
- the background frame (`0x4135d0`), which the in-game menu screens run behind themselves: the Esc menu (state 2 in `0x414630`, screens `0x4083b0`, `0x402cd0`, `0x406010`).

The title menu, briefing screen and score screen do **not** run it, so the menu track and the win or lose track play once and then it is silent.

## 3. The map music value (settings `+0x24`) and the random rule

The map's settings block `+0x24` (u32, loaded at `0x472cf4`) is passed to `0x413dd0` at mission start (`0x413f70`, `0x4143f0`). Only the low 16 bits are used. All 22 shipped maps (m1-m15, mp1-mp6, mpdthbowl) hold **0**.

**Confirmed rule (`0x413dd0`):**

- value **2 or more** plays exactly that track number and loops it as in 2.3. There is no range check on this path, so a value above the disc's track count plays nothing. Values 2, 3 and 4 would play the menu, win and lose tracks.
- value **0 or 1** picks a random track as follows. Take the millisecond system clock (`timeGetTime`, not the game's `rand()`) modulo N. If the result is under 5, add 5. That is the track.
  - With N = 15 (confirmed in section 2), the result is 0..14 and the track is **5..14**. In general the range is 5..N-1.
  - Tracks 5 to 9 each come up 2 times in 15 (the raw results 0-4 and 5-9 both land there). Tracks 10 to 14 each come up 1 time in 15.
  - Track 15 can never be picked at random.
- The same random rule is used by the C key (it passes 0).
- The earlier note said values below 2 mean random "5 or higher". That is right in effect. The upper bound is N-1 = 14, and the draw is uneven as above.
- If N is below the previously played track number (a different disc swapped in), the random path is used even for an explicit value. Ignore this in a port.

## 4. Movies (Smacker)

The exe has no Smacker library. It starts the disc's `smackplw.exe` as a separate process for each movie and waits for it to finish.

### 4.1 Files

All four are on the disc in `VidiWell\` next to `SMACKPLW.EXE`. **None is in the install folder.** The exe finds the folder by scanning drive letters A-Z for a CD-ROM drive that has a `VidiWell` folder (`0x410b00`) and keeps that path.

| file | frames, rate, length | audio | when it plays |
|---|---|---|---|
| `HOT_B.SMK` | 299 at 30 fps, 10.0 s | 22050 Hz, 16-bit, mono | start-up, first |
| `SOAR.SMK` | 693 at 30 fps, 23.1 s | 22050 Hz, 16-bit, stereo | start-up, second |
| `STANSUNG.SMK` | 1677 at 24 fps, 69.9 s | 22050 Hz, 16-bit, stereo | start-up, third |
| `NICHODON.SMK` | 716 at 15 fps, 47.7 s | 22050 Hz, 16-bit, stereo | ending: the campaign has no next mission |

All four are 320x240 and are stretched by the player to 640x480. The audio format comes from the Smacker header bits (public Smacker layout), so treat mono vs stereo as a **guess** for hot_b until a decoder reads the audio track.

### 4.2 When each plays

- **Start-up** (`0x409160`, state 0 of the main state machine `0x414630`): `HOT_B`, then `SOAR`, then `STANSUNG`, back to back. The command lines are built at `0x409160`: width 640, height 480, "disable pause control" (`/U1`), borderless (`/I4`), keep playing if focus is lost (`/J`). After the third movie the exe starts CD track 2 and goes to the main menu. This happens on every launch.
- **Ending** (`0x4025c0`, called from the menu runner `0x403370` when the campaign flow `0x403130` reports the campaign is finished, see cpg.md): stop the CD, play `NICHODON.SMK` (same options except no `/I4` and no `/J`), reload the menu graphics and return to the title menu. No music is started afterwards. **Guess:** the title menu stays silent until the next mission. Running the original through to the end would confirm it.
- No movie plays between missions, on a win, or on a loss. Only the four above exist.

### 4.3 How they are played (`0x409060`)

Launch the player, then wait in a loop (800 ms sleeps) until a window titled "SmackPlay" exists. Then set the display to 640x480 8-bit, put the player window on top, wait until the player process ends, and restore the game's palette surface. Before launching, the exe reads the Escape key state once (`GetAsyncKeyState`) to clear a pending press. If the process cannot be started the movie is silently skipped and the game goes on.

### 4.4 Skip key and config

- `res/beatdown.cfg` has only `DisplayFPS` and `Campaign`. **No cfg key skips or disables a movie.**
- The exe has no skip code. The player itself decides. **Confirmed from `SMACKPLW.EXE`** (the disc's player, read as code): its window procedure queues key presses and characters, and the playback loop reads them one at a time. The keys are: **`.` (period) skips the current movie** and goes on to the next one; **Esc**, and closing the window, **quits** the player; **Space** pauses, but only if pause is enabled; **Enter** skips only while paused. The player's help text says `/U##` disables controls: 1 = pause, 2 = skip, 4 = quit. Every Beatdown command line uses `/U1` (the three intros and the ending), so pause is off and Space does nothing, Enter cannot skip because nothing can pause, and `.` and Esc stay active. Mouse button releases only bump counters that nothing reads, so **a click does not skip**. The intro sequence plays three movies in one player run, so `.` skips one movie and the next starts.
- A port that replaces the player should skip on any key or click, play the three intros in the order above, and play the ending when the campaign is finished.

## How this was proven

- Sound entry numbers: the exe's loader (`0x4106c0`) reads the 1032-byte container header into a stack buffer and passes each sound its file offset from the offset table. Each stack variable's distance from the buffer start gives its table index. The index matches the container's actual WAV entries (22, 25-29, 31-42, 46-48, 58 here, and 30, 43, 44, 45 in the menu loaders), and entry 24 has no loader.
- Events: every caller listed was read, and the surrounding code (attack class, animation step, order, purchase) was matched against units.md, combat.md, economy.md and ai.md. Callers were found by byte-scanning the exe for each sound object's address and for every call to `0x40c7d0` and `0x40c8f0`.
- Volume, pan, loop: read from the instructions of `0x40c7d0` and `0x40c8f0` and the push arguments at each flat-play call (pan 0, loop 0 in game; loop 1 only for menu entry 30).
- Music: `0x413dd0` read in full, the track count and random rule worked out on paper with N = 15, track numbers checked against the disc's cue sheet (track 2 is 80.5 s, which also matches the exe's own start-up length check). Shipped map values read with the repo's map-objects decoder.
- Movies: command lines, call order, the process wait and the player's switch help (from the disc's `SMACKPLW.EXE`), plus the four Smacker headers (frame count, rate, size).
- Not run in the original: nothing here was observed by playing the game. Every **guess** above names what would confirm it.
