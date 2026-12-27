# Build

C++20, CMake, and SDL2. The engine is a static library (`beatdown_engine`) plus the `beatdown` executable. Tests link the library and do not use game data.

## Ubuntu / Debian (x86_64 desktop)

```bash
sudo apt install build-essential cmake pkg-config libsdl2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
./build/beatdown --windowed
./build/beatdown --headless --frames 2 --screenshot /tmp/beatdown.png --base 640x480
./build/beatdown --viewer --windowed --data /path/to/Beatdown
```

`--base` is `640x480` (default) or `800x600`. Fullscreen desktop is the default. `--windowed` opens a 2x window. `--scale N` (or `BEATDOWN_SCALE`) overrides the saved scale for this run: `fit` or `0` is the largest integer that fits, and a positive N is that factor clamped so the frame still fits. The frame is drawn at the base resolution and integer-scaled with nearest filtering, centered, with black bars. The scale uses the physical drawable (`SDL_WINDOW_ALLOW_HIGHDPI`, `SDL_GetRendererOutputSize` / `SDL_GL_GetDrawableSize`), not the logical desktop a fractional-scale compositor reports. On a 1920x1080 drawable, 640x480 is 2x (1280x960). A KDE 1.5x desktop that reports 1280x720 still draws that 2x image. The log line includes the window size, the drawable size, and the scale.

SDL2 is found with `find_package`, then pkg-config.

## Fedora aarch64 (Armada / Retroid Pocket 6)

Fedora's `SDL2` package is sdl2-compat, which dlopens SDL3 and does not ship the Wayland or KMSDRM drivers this handheld needs. CI builds SDL 2.32.10 the same way as the owner's OpenSpades port (`ci/fedora-aarch64-build.sh`) and bundles `libSDL2-2.0.so.0` next to the binary with rpath `$ORIGIN`.

The GitHub Actions job runs that script in a `fedora:44` container on `ubuntu-24.04-arm`. The artifact is `beatdown-fedora44-aarch64.tar.gz`.

## Launching on the device

Extract the aarch64 tarball into its own directory. Copy `beatdown.conf.example` to `beatdown.conf` and set `data=` to the folder of Beatdown files you legally own, or export `BEATDOWN_DATA`. The archive also includes `setup-from-disc.sh`, which reads a BIN/CUE and writes those paths for you. The Armada section below has the package list and the command. Then:

```bash
./launch-beatdown.sh
```

The script `cd`s to its directory, sets `SDL_VIDEODRIVER=wayland,x11` when that variable is unset and `--headless` was not passed (Wayland, then X11), and passes `--data` from the environment or `beatdown.conf`. Inside Gamescope it asks for Wayland only. `--headless` forces the dummy video and audio drivers in the engine, even if `SDL_VIDEODRIVER` is already set. `launch-beatdown-gamescope.sh` is the Game Mode helper.

### KDE desktop

Keep `beatdown.desktop` next to `launch-beatdown.sh` and copy it to `~/.local/share/applications/`, or edit `Exec` to the absolute path of the script. `%k` is the desktop file's own location, so the two files need to stay together if you use the file as shipped.

### Steam Game Mode (non-Steam game)

1. Desktop Mode: open Steam once, then run `./install-steam-shortcut.sh` from the bundle. That registers `launch-beatdown.sh` and backs up `shortcuts.vdf`.
2. Or add it by hand: Games, Add a Non-Steam Game, choose `launch-beatdown.sh` (enable "all files" if the picker hides scripts).
3. Return to Game Mode. Steam launches non-Steam games under Gamescope at 1920x1080. The script asks SDL for Wayland. 640x480 integer-scales 2x to 1280x960, letterboxed.
4. Set `BEATDOWN_DATA` in the game's launch options if you do not use `beatdown.conf`, for example `BEATDOWN_DATA=/home/armada/Games/Beatdown %command%`.

Rear buttons: [DEVICE.md](DEVICE.md).

## Command line

```text
beatdown [--data DIR] [--windowed] [--scale N|fit] [--headless] [--frames N]
         [--screenshot FILE] [--base 640x480|800x600] [--bindings FILE]
         [--viewer] [--sprite PATH] [--frame N] [--sheet FILE]
         [--map PATH] [--camera X,Y] [--overview FILE] [--overview-scale N]
         [--bench N] [--units on|off] [--demo] [--anim-time MS]
         [--anim-test FILE] [--anim-bank N] [--script FILE]
         [--sim-ticks N] [--debug-log N] [--debug]
         [--mission NAME] [--menu-script FILE]
         [--skirmish-opponents N] [--skirmish-predict steady|mixed|wild]
         [--skirmish-difficulty easy|normal|hard] [--seed N] [--ai-player]
         [--music DIR] [--movies DIR] [--audio-test FILE] [--video-test NAME]
```

`--data` accepts the game root or the installer folder `Program_Executable_Files`. Names are matched without case, including movies in `VIDIWELL/` and a music folder under the data directory. `--headless` uses SDL's dummy video driver. `--frames` exits after N frames (headless defaults to 1). `--screenshot` writes the logical frame, not the scaled window, as a PNG. `--video-test` takes a movie path or a bare name such as `HOT_B`. `--bench` accepts `--map` or `--mission`. `--audio-test` mixes CD track 2 from `--music` when that folder has one.

`--viewer` opens the palette and sprite browser. The main menu's VIEWER row is only present with `--debug`. D-pad up and down change sprite, left and right change frame, shoulders change file, A plays and pauses, X and Y change palette, B goes back. A rear paddle, or Shift, skips 10 entries. The same actions are on the keyboard via `config/bindings.cfg` (arrows, brackets, Enter, Q, E, Backspace, Shift).

```text
beatdown --viewer --headless --data DIR --sprite res/sample.csp --frame 0 --screenshot out.png
beatdown --viewer --headless --data DIR --sprite res/sample.csp --frames 4 --sheet out.png
beatdown --map PATH --units on --headless --camera X,Y --screenshot out.png
beatdown --map PATH --units on --headless --overview out.png --overview-scale N
beatdown --map PATH --units on --headless --bench N
beatdown --data DIR --anim-test out.png --anim-bank 0 --anim-time MS
beatdown --map PATH --units on --headless --script orders.txt --screenshot out.png
beatdown --map PATH --units on --headless --sim-ticks N --screenshot out.png
beatdown --map PATH --headless --debug-log N --sim-ticks N
beatdown --data DIR --mission NAME --headless --sim-ticks N
beatdown --data DIR --mission maps/mpX.map --skirmish-opponents N --seed S --headless --sim-ticks T
beatdown --data DIR --mission maps/mpX.map --ai-player --seed S --headless --sim-ticks T
beatdown --data DIR --menu-script FILE --headless
beatdown --data DIR --menu-script FILE --seed S --skirmish-opponents N --skirmish-difficulty hard --headless --sim-ticks T
beatdown --audio-test mix.wav
beatdown --video-test FILE.smk --frames N --screenshot out.png
```

`--map` draws the play area. The right stick, d-pad, and the cursor near a screen edge scroll the camera, clamped to the map. Back during a match opens the pause menu. With `--debug` (or `BEATDOWN_DEBUG`), Back toggles the cell and flag overlay instead. The MAPS list is part of the milestone-1 input test and opens only in that debug session. `--overview` writes the whole play area, scaled down so the longer side stays within 4096 unless `--overview-scale` asks for a factor. `--bench N` prints average and 95th-percentile milliseconds for N frames, times N path searches, and runs N combat ticks with gang AI active.

On a map, X attacks when the cursor is on a living unit that is not in the player's gang. Otherwise X is a move order. The sim steps 16 ms at a time. `--sim-ticks N` runs N of those steps and prints each unit's id, cell, state, hp, cash, score, order and the selection count. `--debug-log N` prints that line every N ticks. With no `--camera`, the view starts on the player's unit, the same frame cycling onto that unit uses. A one-line cash and score readout sits in the 640x480 frame.

`--mission NAME` loads that campaign key (`m1`) or map path and logs the objectives, starting gangs, carried cash, and triggers, then the objective state and `result win|lose|play tick=N`. `--menu-script` replays the same controller lines through the menus. `--sim-ticks` still draws only the last frame. With no `--map`, `--mission`, or `--viewer`, the engine opens the main menu.

The menus are controller-driven: main, campaign, continue, skirmish, options, pause (Start), and quit. No menu art is specified, so they are drawn with the engine font. A on the campaign name row opens the on-screen keyboard. Back or F2 still opens it too. Inside the keyboard, A types, B deletes, X inserts a space, and Y or Start confirms. Campaign progress is saved under the XDG data dir (`$XDG_DATA_HOME/beatdown/campaign.progress`, or `$HOME/.local/share/...`), not in the game folder. `BEATDOWN_PROGRESS` overrides that path. Skirmish lists `mp*.map`. Setup follows `docs/rules/skirmish-setup.md`: money, units, hp and ammo come from the map records, empty gangs are deleted, gang 4 is computer-run, and win/loss is checked every 4000 ms. On one device the other occupied gangs are computer opponents instead of being deleted (`docs/engine/skirmish-ai.md`). Shop clicks, menu sounds, and movie skip keys are in `docs/engine/presentation.md`. The skirmish menu's opponents row (1-3, default every slot the map occupies), predictability row, and difficulty row (easy, normal, hard) move with the d-pad or the left stick, the same as the other menus. Normal is the default. The choice is saved in the settings file. `--skirmish-opponents 0` keeps the original delete-and-end path. `--seed N` fixes the skirmish session seed. `--skirmish-difficulty hard` is the computer behaviour from before the slider. `--ai-player` also drives gang 0, so a headless sim can reach the WIN or LOSS screen with no input. Those flags are also accepted with `--menu-script` and apply when the script starts an mp map (`docs/engine/skirmish-ai.md`). On a skirmish, a computer member with no route and no target inside 350 px walks toward the nearest enemy so the match can end. That seek is not campaign behaviour.

On a map, the left stick moves the cursor. A selects the player's unit under the cursor, and holding A drags a box. Paddle 1 adds to the selection. X attacks an enemy under the cursor, and orders a walk when the cursor is on open ground. A group whose spread is under 133 px keeps its shape. Paddle 2 queues that cell. Y stops. B deselects. With nothing selected it does nothing, so a normal match cannot fall through to the milestone-1 input test (four colored squares and the button line). `--debug` restores that close. The shoulders cycle the player's units. The triggers are control groups 1 and 2: hold paddle 1 and pull a trigger to store the selection, pull it alone to recall. `--script` replays timed lines on a fixed 16 ms step. `button`, `axis`, and `cursor` are controller input. Three more lines name units and cells directly, so a script does not need the camera, the cursor, or the shoulders (shoulder-cycle recenters the camera and replaces the selection):

```text
0 select 1,2,3
0 attack 35
16 move 10,4
```

`select` takes map slot ids (the same number as `unit N` in the log) and selects those and nothing else. `attack` aims every selected member at that unit's cell at the moment the line runs, one cycle, the same as a click. A later `attack` line is another click. `move` orders the selection to walk to that cell. The camera stays where it is. Keyboard and mouse mirror the controller actions on a desktop.

`kill` is test-only. It is accepted only when both `--headless` and `--script` are set, and it is an error in any other run, including a menu script. `0 kill 35` sets that unit's hp to 0 and then the usual death check, score update, and objective check run. The log line is `debug kill 35`, which is not a player action.

`--units on` draws each used unit record from `res/alforno.23` in pass 1, before that cell's walls, and adds `blood.csp`, `bloodspt.csp`, and `molotov.csp` when the record asks for them. `--units off` leaves the map bare. The default draws units when those files are present. `--demo` cycles every unit through its actions and directions while the camera controls keep working. `--anim-test` writes one bank as eight directions by six action slots. The frame comes from the unit timing table in `beatdown.exe` when row 0 matches; otherwise the sheet still writes, using placeholder periods. `--anim-time` freezes that clock for a screenshot or the sheet. A missing or unreadable table does not stop a map from loading.

`--frame` is the file-order frame index. `--frames` with `--sheet` is how many of those frames to put in the grid (0 means every frame). Sprites are drawn integer-scaled with nearest filtering inside the 640x480 view. The record has no hotspot, so none is drawn.

Bindings live in `config/bindings.cfg`.

## Audio, video, options

Sound events are the `BEATDOWN.DAT` entries in `docs/rules/audio-video.md`, with that page's volume and pan. A missing device or a missing file is not fatal.

`--music DIR` (or `music=` in `beatdown.conf`, or `BEATDOWN_MUSIC`) is a folder of ripped CD tracks: wav, ogg, or flac. Track 2 is the menu, 3 a win, 4 a loss. A mission plays the map's `+0x24` track, or a random track 5-14, and loops it. A missing track is logged and the game continues.

Startup plays `HOT_B.SMK`, then `SOAR.SMK`, then `STANSUNG.SMK`. Those files ship on the disc in `VIDIWELL/`, not in the install folder. The engine looks in `--movies DIR` (or `movies=` in `beatdown.conf`, or `BEATDOWN_MOVIES`), then `VIDIWELL` under the data folder, then the rest of the data folder. Names are matched without case, and a symlink is followed. Skip-intro skips them. A headless `--script` or `--mission` run skips them too, so the sim does not depend on whether the movies are there. A, Start, a key, or a click skips the movie that is playing. `NICHODON.SMK` plays when the campaign is finished. Nothing plays between missions. A missing movie is logged and is not fatal.

Options (from the main menu) is controller-driven: music volume, SFX volume, skip intro, scale (fit, 1x, 2x, 3x), and the FPS overlay. Left and right change the row. A steps a volume up or toggles the others. Settings are written to `$XDG_CONFIG_HOME/beatdown/settings.cfg`, or `$HOME/.config/beatdown/settings.cfg`. `BEATDOWN_CONFIG_DIR` overrides that directory. `DisplayFPS` in `res/beatdown.cfg` is the overlay default until a setting is saved.

`--bench N` still prints average and 95th-percentile milliseconds for the map renderer. In a window it also plays N presented frames and prints `frame bench frames=N avg=… ms p95=… ms`, then exits. `--audio-test FILE` writes a short stereo WAV mix with no device. `--video-test FILE` decodes N frames to PNG and fails if the file is not a Smacker movie.

### Armada OS / Gamescope

The Fedora aarch64 archive and the x86_64 archive both contain `launch-beatdown.sh`, `launch-beatdown-gamescope.sh`, `setup-from-disc.sh`, `install-steam-shortcut.sh`, `steam_shortcut.py`, `beatdown.desktop`, and `beatdown-gamescope.desktop` next to the binary.

Bring your own files from a BIN/CUE of a Beatdown disc you legally own. The script only reads the image. From the extracted bundle:

```bash
./setup-from-disc.sh /path/to/BEATDOWN.cue
```

The script splits the BIN/CUE itself (python3, which Fedora already has). `bchunk` is not required. `flac` is optional: `ffmpeg` is the fallback, and without either encoder the CD audio stays wav. The data track is read with a current `7zz`/`7z` when that can see `DATA1.CAB`, otherwise with `isoinfo` from `genisoimage`. Fedora 42, including the toolbox image, has no `7zip` package, and `p7zip`'s `7za` 16.02 cannot open this disc. `bsdtar` lists this disc as empty because the Joliet table is malformed, so it cannot be the only ISO tool.

On atomic Armada the host is read-only (`rpm-ostree` is not usable). If `unshield` is missing and `toolbox` is installed, the script creates a Fedora toolbox named `beatdown-setup` and runs `sudo dnf install -y unshield flac genisoimage` inside it (sudo there does not ask for a password), then unpacks the cabinet in that container. `--no-toolbox` skips that and prints the same install command. Details are in [packaging/README.md](../packaging/README.md).

Files land in `${XDG_DATA_HOME:-~/.local/share}/beatdown/game`: `data/` from the InstallShield "Program Executable Files" group in `DATA1.CAB`, `music/` as `trackNN.flac` (or `.wav`) for audio tracks 2-15, and `movies/` from `VIDIWELL/*.SMK`. A second argument replaces that directory. The split image is written there too, so leave about 1 GB free for the temp files and the install. The script writes `beatdown.conf` next to `launch-beatdown.sh` and installs a desktop launcher. Re-running skips a step that already finished for this image.

Then register Steam / Game Mode:

1. Desktop Mode: open Steam once, then `./install-steam-shortcut.sh` (or `./setup-from-disc.sh --steam DISC.cue`). The helper backs up `shortcuts.vdf` and leaves other shortcuts alone.
2. Game Mode: Gamescope provides Wayland at 1920x1080. The script asks SDL for Wayland. Leave the launch options empty when `beatdown.conf` is next to the script.
3. The shipped `beatdown.desktop` stays next to `launch-beatdown.sh` (`%k` is that file's own directory). The setup script's launcher is the same entry with the bundle path filled in, under `~/.local/share/applications/`. `beatdown-gamescope.desktop` starts the Gamescope helper.

To point at files you already have, skip the disc script. Copy `beatdown.conf.example` to `beatdown.conf` and set `data=`, `music=`, and `movies=` yourself. The same keys in the XDG settings file are used when `beatdown.conf` does not set them.

On device, measure a mission with `./launch-beatdown.sh --map maps/m1.map --bench 300` and read `frame bench` for average and p95 frame time. The FPS line in the corner is the same clock; turn it off in Options.
