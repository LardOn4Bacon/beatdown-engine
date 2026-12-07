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
```

`--base` is `640x480` (default) or `800x600`. Fullscreen desktop is the default. `--windowed` opens a 2x window. The frame is drawn at the base resolution and integer-scaled with nearest filtering, centered, with black bars. On a 1920x1080 display, 640x480 is 2x (1280x960).

SDL2 is found with `find_package`, then pkg-config.

## Fedora aarch64 (Armada / Retroid Pocket 6)

Fedora's `SDL2` package is sdl2-compat, which dlopens SDL3 and does not ship the Wayland or KMSDRM drivers this handheld needs. CI builds SDL 2.32.10 the same way as the owner's OpenSpades port (`ci/fedora-aarch64-build.sh`) and bundles `libSDL2-2.0.so.0` next to the binary with rpath `$ORIGIN`.

The GitHub Actions job runs that script in a `fedora:44` container on `ubuntu-24.04-arm`. The artifact is `beatdown-fedora44-aarch64.tar.gz`.

## Launching on the device

Extract the aarch64 tarball into its own directory. Copy `beatdown.conf.example` to `beatdown.conf` and set `data=` to the folder of Beatdown files you legally own, or export `BEATDOWN_DATA`. Then:

```bash
./launch-beatdown.sh
```

The script `cd`s to its directory, sets `SDL_VIDEODRIVER=wayland,x11` when that variable is unset (Wayland, then X11), and passes `--data` from the environment or `beatdown.conf`.

### KDE desktop

Keep `beatdown.desktop` next to `launch-beatdown.sh` and copy it to `~/.local/share/applications/`, or edit `Exec` to the absolute path of the script. `%k` is the desktop file's own location, so the two files need to stay together if you use the file as shipped.

### Steam Game Mode (non-Steam game)

1. Desktop Mode: Steam, Games, Add a Non-Steam Game to My Library.
2. Choose `launch-beatdown.sh` (enable "all files" if the picker hides scripts).
3. Return to Game Mode. Steam launches non-Steam games under Gamescope. The script asks SDL for Wayland first, which is what Gamescope provides.
4. Set `BEATDOWN_DATA` in the game's launch options if you do not use `beatdown.conf`, for example `BEATDOWN_DATA=/home/armada/Games/Beatdown %command%`.

Rear buttons: [DEVICE.md](DEVICE.md).

## Command line

```text
beatdown [--data DIR] [--windowed] [--headless] [--frames N]
         [--screenshot FILE] [--base 640x480|800x600] [--bindings FILE]
```

`--data` checks that the directory exists and logs the file names. It does not open or parse the files. `--headless` uses SDL's dummy video driver. `--frames` exits after N frames (headless defaults to 1). `--screenshot` writes the logical frame, not the scaled window, as a PNG.

Bindings live in `config/bindings.cfg`.
