# Engine rules

Specs come only from Beatdown Decoder, and they are written down in [../formats/](../formats/). The engine implements a format only from those documents. It must not guess a layout, a magic number, or a field.

No game data, extracted assets, or decompiled code belong in this repository. Tests use synthetic fixtures.

Milestone 1 does not read `BEATDOWN.DAT`, palettes, or sprites. Those specs are for a later milestone.
