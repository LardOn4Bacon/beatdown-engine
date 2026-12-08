# Beatdown file format specs

Specs here come only from Beatdown Decoder. The engine implements only what is written here and never guesses a format.

No game data, extracted assets, or decompiled code belong in this repo. Tests use synthetic fixtures built from these specs.

- [palette.md](palette.md) — game palette (BMP colour tables in `BEATDOWN.DAT`)
- [sprite-container.md](sprite-container.md) — `BEATDOWN.DAT` / `alforno.23` container and shared RLE frames
- [cti.md](cti.md) — city tilesets
- [map.md](map.md) — mission maps, isometric layout and draw order
- [map-objects.md](map-objects.md) — map units, building tables and mission win conditions
- [lmp.md](lmp.md) — light maps
- [lut.md](lut.md) — `gamelt.lut` / `gametr.lut`
- [cfg.md](cfg.md) — `res/beatdown.cfg` game config
- [cpg.md](cpg.md) — campaign file and mission order
- [../rules/audio-video.md](../rules/audio-video.md) — which `BEATDOWN.DAT` sounds play when, CD music tracks, and the Smacker movies
