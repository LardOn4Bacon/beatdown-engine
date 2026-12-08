# beatdown-engine

Clean-room native engine for Beatdown (1999), aimed at the Retroid Pocket 6 running Armada OS (Fedora aarch64, Mesa freedreno/Turnip, KDE / Gamescope Wayland, 1080p).

Bring your own legally owned Beatdown files. Point the engine at that folder with `--data` (or `BEATDOWN_DATA`, or `data=` in `beatdown.conf`). This repository does not contain game data.

No extracted art, audio, maps, text, or decompiled code belong here. File formats are specified only in [`docs/formats/`](docs/formats/), from Beatdown Decoder. The engine does not guess a format. Palette tables, the resource container, RLE frames, `.csp` files, city tiles, mission maps, and the unit sprites in `alforno.23` are read only as those documents describe. WAV entries in the container are PCM. Which entry is which sound effect is not specified, so those events are hooked and silent. CD music is the tracks you rip yourself (`--music`). The only named movie is `nichodon.smk`.

Build and device notes: [docs/README.md](docs/README.md), [docs/DEVICE.md](docs/DEVICE.md).

## Credits

- Beatdown (1999) by Soar Software / HOT-B — the original game. It is not in this repository.
- [SDL2](https://libsdl.org/) — window, renderer, game controller, and audio.
- [libsmacker](https://github.com/JonnyH/libsmacker) 1.2.0 (LGPL-2.1) — Smacker video. Sources are in `third_party/libsmacker`.
- [stb_vorbis](https://github.com/nothings/stb) (public domain) — Ogg Vorbis music.
- [dr_flac](https://github.com/mackron/dr_libs) (public domain or MIT-0) — FLAC music.
