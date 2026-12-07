#!/usr/bin/env python3
"""Beatdown mission map (.map) and light map (.lmp).

.map layout (little endian), loader at 0x416db0. Every block is read in this order:
  u16      version (10 in every shipped map)
  u16      width  W  (play area: x < W)
  u16      height H  (play area: y < H)
  u16[200][200]  cell grid, row-major, index = y*200 + x. Value is a tile
                 definition index in the city .cti (1000 = the off-map filler def)
  u8[0x400]      64 x 16-byte records: building rectangles (x0,y0,x1,y1 as i32)
  u8[0x400]      64 x 16-byte records (meaning not fully traced)
  u8[0x8a60]     216 x 164-byte object/unit records (not decoded here)
  char[12]       tileset name, e.g. "LA.til"; the game swaps the extension for ".cti"
  u8 n, char[n]  mission title
  u16 n, char[n] briefing text (CRLF)
  u8[0x34]       mission flags; byte 0x20 != 0 means "load <map>.lmp"

.lmp: u8[200][200], same indexing as the grid. Value = gamelt.lut row for that cell.

Screen placement (from the view builder 0x416480): diamond isometric, 64x48 cells.
  cell (x,y) anchor  sx = (x - y) * 32,  sy = (x + y) * 24
  each tiledef layer is drawn with its top-left at (sx + xoff, sy - yoff)
Draw order: 6 passes (0..5); inside a pass, rows of constant x+y top to bottom,
and x ascending inside a row. A layer is drawn in the pass equal to its pass field.

usage:
  mapfile.py --dat BEATDOWN.DAT --map maps/M1.map --cti maps/la.cti --out DIR
  mapfile.py --dat BEATDOWN.DAT --map maps/m2.map --cti maps/la.cti \\
             --lmp maps/m2.lmp --lut gamelt.lut --out DIR
"""
import argparse
import array
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cti import Tileset, to_rgba
from palette import load_game_palette

GRID = 200
TW, TH = 64, 48


def _find_beside(path, name):
    """Case-insensitive lookup of `name` in the same directory as `path`."""
    d = os.path.dirname(os.path.abspath(path)) or "."
    want = name.lower()
    try:
        names = os.listdir(d)
    except OSError:
        return None
    for f in names:
        if f.lower() == want:
            return os.path.join(d, f)
    return None


class MapFile:
    def __init__(self, path):
        d = open(path, "rb").read()
        self.path = path
        self.version, self.w, self.h = struct.unpack_from("<3H", d)
        p = 6
        grid = array.array("H")
        grid.frombytes(d[p:p + 2 * GRID * GRID])
        if len(grid) != GRID * GRID:
            raise ValueError("short cell grid")
        self.grid = grid
        p += 2 * GRID * GRID
        self.rects = [struct.unpack_from("<4i", d, p + 16 * i) for i in range(64)]
        p += 0x400
        self.block2 = d[p:p + 0x400]
        p += 0x400
        self.objects = [d[p + 164 * i:p + 164 * (i + 1)] for i in range(216)]
        p += 0x8a60
        self.tileset_name = d[p:p + 12].split(b"\0")[0].decode("latin1")
        p += 12
        n = d[p]
        self.title = d[p + 1:p + 1 + n].decode("latin1")
        p += 1 + n
        n = struct.unpack_from("<H", d, p)[0]
        self.briefing = d[p + 2:p + 2 + n].decode("latin1")
        p += 2 + n
        self.flags = d[p:p + 0x34]
        p += 0x34
        self.trailing = d[p:]  # not read by the game loader
        self.uses_lmp = self.flags[0x20] != 0

    def cell(self, x, y):
        return self.grid[y * GRID + x]

    @property
    def city(self):
        return os.path.splitext(self.tileset_name)[0].lower()

    def default_cti_path(self):
        return _find_beside(self.path, self.city + ".cti")

    def default_lmp_path(self):
        # the game builds "<mapname minus 4 chars>.lmp"; Windows is case-insensitive
        stem = os.path.splitext(os.path.basename(self.path))[0]
        return _find_beside(self.path, stem + ".lmp")


def load_lmp(path):
    data = open(path, "rb").read()
    if len(data) < GRID * GRID:
        raise ValueError("short .lmp: %d bytes" % len(data))
    return data[:GRID * GRID]


def load_gamelt(path):
    d = open(path, "rb").read()
    if len(d) < 16 * 256:
        raise ValueError("short gamelt.lut: %d bytes" % len(d))
    return [d[r * 256:(r + 1) * 256] for r in range(16)]


def render(m, ts, pal, lmp=None, lut=None, full=False, passes=range(6)):
    """Compose the map. full=False keeps only cells inside W x H."""
    nx = GRID if full else m.w
    ny = GRID if full else m.h
    ox = ny * 32 + 64
    oy = 260  # margin for tall layers
    W = (nx + ny) * 32 + 128
    H = (nx + ny) * 24 + oy + 64
    out = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    cache = {}

    def sprite(img, dark, row):
        k = (img, dark, row)
        if k not in cache:
            f = ts.image(img, dark)
            cache[k] = to_rgba(f, pal, lut[row] if row else None) if f else None
        return cache[k]

    for pa in passes:
        for s in range(nx + ny - 1):
            for x in range(max(0, s - ny + 1), min(nx, s + 1)):
                y = s - x
                td = ts.defs[m.cell(x, y)]
                sx = (x - y) * 32 + ox
                sy = (x + y) * 24 + oy
                for L in td.layers:
                    if L.pass_ != pa:
                        continue
                    dark = False
                    row = 0
                    if lmp is not None:
                        if L.light == 0:
                            row = lmp[y * GRID + x]
                        elif L.light == 2:
                            dark = True
                        elif L.light == 3:
                            continue
                    im = sprite(L.image, dark, row)
                    if im:
                        out.alpha_composite(im, (sx + L.xoff, sy - L.yoff))
    return out.convert("RGB")


def write(im, outdir, name):
    path = os.path.join(outdir, name)
    im.save(path)
    print("wrote", os.path.abspath(path))


def write_small(im, outdir, name, max_side=2000):
    sm = im.copy()
    sm.thumbnail((max_side, max_side))
    write(sm, outdir, name)


def main(argv=None):
    p = argparse.ArgumentParser(description="Render a Beatdown .map with its city tileset.")
    p.add_argument("--dat", required=True, help="path to BEATDOWN.DAT (for the game palette)")
    p.add_argument("--map", action="append", required=True, help="path to a .map file (repeatable)")
    p.add_argument("--cti", help="path to the city .cti (default: <city>.cti next to the map)")
    p.add_argument("--lmp", help="path to a .lmp (default: <mapstem>.lmp next to the map, if present)")
    p.add_argument("--lut", help="path to gamelt.lut (required to apply lighting)")
    p.add_argument("--out", required=True, help="directory for output PNGs")
    p.add_argument("--full", action="store_true", help="render the whole 200x200 grid, not just W x H")
    p.add_argument("--entry", type=int, default=4, help="BEATDOWN.DAT palette entry (default 4)")
    args = p.parse_args(argv)

    os.makedirs(args.out, exist_ok=True)
    pal = load_game_palette(args.dat, entry=args.entry)
    lut = load_gamelt(args.lut) if args.lut else None
    ts_cache = {}

    for path in args.map:
        m = MapFile(path)
        cti_path = args.cti or m.default_cti_path()
        if not cti_path:
            p.error("no .cti for tileset %r (pass --cti)" % m.tileset_name)
        if cti_path not in ts_cache:
            ts_cache[cti_path] = Tileset(cti_path)
        ts = ts_cache[cti_path]
        name = os.path.splitext(os.path.basename(path))[0]
        print(name, "v%d" % m.version, "%dx%d" % (m.w, m.h), m.tileset_name,
              repr(m.title), "night" if m.uses_lmp else "day")
        im = render(m, ts, pal, full=args.full)
        write(im, args.out, "map_%s.png" % name)
        write_small(im, args.out, "map_%s_small.png" % name)

        lmp_path = args.lmp or m.default_lmp_path()
        if lmp_path:
            if lut is None:
                print("note: %s present but --lut not given; skipping lit render" % lmp_path)
            else:
                if not m.uses_lmp:
                    print("note: %s exists but the map night flag (byte 0x20) is 0; "
                          "the game would not load this .lmp" % lmp_path)
                lim = render(m, ts, pal, load_lmp(lmp_path), lut, full=args.full)
                write(lim, args.out, "map_%s_lit.png" % name)
                write_small(lim, args.out, "map_%s_lit_small.png" % name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
