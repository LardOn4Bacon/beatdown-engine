#!/usr/bin/env python3
"""Load the Beatdown game palette from a BEATDOWN.DAT container entry.

The game palette is not a standalone file. It is the 256-entry colour table of
the in-game BMPs stored inside BEATDOWN.DAT (entry 4 is the first that carries
it; entries 10, 11, 12-15, 19, 20, 23, 49-53 carry the identical table). BMP
colour tables are RGBQUAD: blue, green, red, reserved, 8 bits per channel
(full 0-255 scale).

usage: palette.py BEATDOWN.DAT [out.png]
"""
import os
import struct
import sys

from PIL import Image

GAME_PALETTE_ENTRY = 4
HEADER_SIZE = 0x408
MAX_ENTRIES = 128


def read_container_entry(dat_path, entry):
    data = open(dat_path, "rb").read()
    hsize, count = struct.unpack_from("<II", data, 0)
    if hsize != HEADER_SIZE or count > MAX_ENTRIES:
        raise ValueError("not a Beatdown container (hsize=%#x count=%d)" % (hsize, count))
    if entry < 0 or entry >= count:
        raise IndexError("entry %d out of range (count=%d)" % (entry, count))
    size = struct.unpack_from("<I", data, 8 + 4 * entry)[0]
    off = struct.unpack_from("<I", data, 8 + 512 + 4 * entry)[0]
    return data[off:off + size]


def bmp_palette(bmp):
    """Return a list of (r, g, b) tuples from an 8-bit BMP colour table."""
    if bmp[:2] != b"BM":
        raise ValueError("not a BMP")
    hdr = struct.unpack_from("<I", bmp, 14)[0]
    bpp = struct.unpack_from("<H", bmp, 28)[0]
    if bpp != 8:
        raise ValueError("expected 8-bit BMP, got bpp=%d" % bpp)
    ncol = struct.unpack_from("<I", bmp, 46)[0] or 256
    po = 14 + hdr
    return [
        (bmp[po + 4 * i + 2], bmp[po + 4 * i + 1], bmp[po + 4 * i])
        for i in range(ncol)
    ]


def load_game_palette(dat_path, entry=GAME_PALETTE_ENTRY):
    return bmp_palette(read_container_entry(dat_path, entry))


def swatch(pal, cell=24):
    im = Image.new("RGB", (16 * cell, 16 * cell))
    px = im.load()
    for i, c in enumerate(pal):
        x0, y0 = (i % 16) * cell, (i // 16) * cell
        for y in range(y0, y0 + cell - 1):
            for x in range(x0, x0 + cell - 1):
                px[x, y] = c
    return im


def main(argv=None):
    argv = sys.argv if argv is None else argv
    if len(argv) < 2 or argv[1] in ("-h", "--help"):
        print("usage: palette.py BEATDOWN.DAT [out.png]", file=sys.stderr)
        return 2
    dat = argv[1]
    out = argv[2] if len(argv) > 2 else "palette.png"
    pal = load_game_palette(dat)
    swatch(pal).save(out)
    print("wrote", os.path.abspath(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
