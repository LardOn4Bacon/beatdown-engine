# Engine rules

Specs come only from Beatdown Decoder, and they are written down in [../formats/](../formats/). The engine implements a format only from those documents. It must not guess a layout, a magic number, or a field.

No game data, extracted assets, or decompiled code belong in this repository. Tests use synthetic fixtures.

Palette tables, resource containers, RLE frames, and `.csp` files are implemented from those specs. A field the spec does not define is not inferred.
