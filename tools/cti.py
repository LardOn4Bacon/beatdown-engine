#!/usr/bin/env python3
"""Beatdown city tileset (.cti).

Layout (little endian), loader at 0x41e510:
  0x0000  56 x 1024 tile definitions, read as one 0xe000-byte block
  0xe000  u16 n                     image count (loader rejects n > 600)
  0xe002  n x (u16 size, size bytes) image set A  (normal art)
  ....    n x (u16 size, size bytes) image set B  (dark copy of each A image)

Each image is the shared RLE frame record body (see sprites.py); width and
height are not stored in the record. The tile-definition layer that uses an
image carries its size (64x48 for a flat ground tile).

Tiledef (56 bytes):
  +0  u8  layer count (0 = unused slot, max 5)
  +1  u8  runtime scratch (engine writes it; 0 in the file)
  +2  u8  unit height offset: units in the cell are drawn this many px higher
  +3  u8  0
  +4  u16 flags (see docs/formats/cti.md)
  +6  5 x layer, 10 bytes each:
        u16 image index (into A, or B when light mode = 2)
        i16 yoff  pixels the image rises above the cell's top-left anchor
        i16 xoff  pixels right of the anchor
        u8  width, u8 height
        u8  pass  draw pass 0..5 (layers are listed in ascending pass)
        u8  light mode: 0 = shade by .lmp, 1 = always full bright,
            2 = draw the B image, 3 = skip when the map is lit

usage:
  cti.py --dat BEATDOWN.DAT --cti maps/la.cti --out DIR
  cti.py --dat BEATDOWN.DAT --cti maps/chicago.cti --cti maps/ny.cti --out DIR
"""
import argparse
import os
import struct
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sprites import decode, guess_height
from palette import load_game_palette

NDEFS = 1024
DEF_SIZE = 56


class Layer:
    __slots__ = ("image", "yoff", "xoff", "w", "h", "pass_", "light")

    def __init__(self, t):
        self.image, self.yoff, self.xoff, self.w, self.h, self.pass_, self.light = t

    def __repr__(self):
        return "L(img=%d y=%d x=%d %dx%d pass=%d light=%d)" % (
            self.image, self.yoff, self.xoff, self.w, self.h, self.pass_, self.light
        )


class TileDef:
    def __init__(self, raw):
        self.n, _, self.unit_dy, _, self.flags = struct.unpack_from("<BBBBH", raw)
        self.layers = [
            Layer(struct.unpack_from("<HhhBBBB", raw, 6 + 10 * k))
            for k in range(self.n)
        ]


class Tileset:
    def __init__(self, path):
        d = open(path, "rb").read()
        self.path = path
        self.defs = [TileDef(d[i * DEF_SIZE:(i + 1) * DEF_SIZE]) for i in range(NDEFS)]
        n = struct.unpack_from("<H", d, NDEFS * DEF_SIZE)[0]
        if n > 600:
            raise ValueError("image count %d > 600" % n)
        p = NDEFS * DEF_SIZE + 2
        sets = []
        for _ in range(2):
            arr = []
            for _ in range(n):
                s = struct.unpack_from("<H", d, p)[0]
                arr.append(d[p + 2:p + 2 + s])
                p += 2 + s
            sets.append(arr)
        if p != len(d):
            raise ValueError("trailing bytes: %d" % (len(d) - p))
        self.raw_a, self.raw_b = sets
        self.n = n
        self.size = {}
        for td in self.defs:
            for L in td.layers:
                self.size.setdefault(L.image, (L.w, L.h))
        self._cache = {}

    def image(self, idx, dark=False):
        key = (idx, dark)
        if key not in self._cache:
            raw = (self.raw_b if dark else self.raw_a)[idx]
            if not raw:
                self._cache[key] = None
            else:
                if idx in self.size:
                    w, h = self.size[idx]
                else:
                    h, w = guess_height(raw)
                self._cache[key] = decode(raw, h, w)
        return self._cache[key]


def to_rgba(frame, pal, lut_row=None):
    w, h, px = frame
    im = Image.new("RGBA", (w, h))
    if lut_row is None:
        im.putdata([pal[v] + (255,) if v >= 0 else (0, 0, 0, 0) for v in px])
    else:
        im.putdata([pal[lut_row[v]] + (255,) if v >= 0 else (0, 0, 0, 0) for v in px])
    return im


def shelf_pack(items, width=2048, pad=4, label_h=12, bg=(60, 60, 70)):
    """items: list of (label, RGBA image or None). Simple shelf packer with labels."""
    pos = []
    x = y = rowh = 0
    for lab, im in items:
        w = (im.width if im else 16) + pad
        h = (im.height if im else 16) + label_h + pad
        if x + w > width:
            x = 0
            y += rowh
            rowh = 0
        pos.append((x, y))
        x += max(w, 28)
        rowh = max(rowh, h)
    S = Image.new("RGB", (width, y + rowh), bg)
    dr = ImageDraw.Draw(S)
    for (lab, im), (x, y) in zip(items, pos):
        dr.text((x + 1, y), str(lab), fill=(255, 255, 0))
        if im:
            S.paste(im, (x + 1, y + label_h), im)
    return S


def image_atlas(ts, pal, dark=False):
    items = []
    for i in range(ts.n):
        f = ts.image(i, dark)
        items.append((i, to_rgba(f, pal) if f else None))
    return shelf_pack(items)


def compose_def(ts, td, pal, dark=False):
    """Draw one tiledef alone, all layers. Anchor is the cell top-left.

    Returns (image, (ax, ay)) where (ax, ay) is the anchor in the image.
    """
    boxes = [(L.xoff, -L.yoff, L.xoff + L.w, -L.yoff + L.h) for L in td.layers]
    x0 = min(0, *[b[0] for b in boxes])
    y0 = min(0, *[b[1] for b in boxes])
    x1 = max(64, *[b[2] for b in boxes])
    y1 = max(48, *[b[3] for b in boxes])
    im = Image.new("RGBA", (x1 - x0, y1 - y0))
    for L in sorted(td.layers, key=lambda L: L.pass_):
        f = ts.image(L.image, dark or L.light == 2)
        if not f:
            continue
        im.alpha_composite(to_rgba(f, pal), (L.xoff - x0, -L.yoff - y0))
    return im, (-x0, -y0)


def def_atlas(ts, pal):
    return shelf_pack([
        (i, compose_def(ts, td, pal)[0])
        for i, td in enumerate(ts.defs) if td.n
    ])


def write(im, outdir, name):
    path = os.path.join(outdir, name)
    im.save(path)
    print("wrote", os.path.abspath(path))


def main(argv=None):
    p = argparse.ArgumentParser(description="Render Beatdown .cti city tilesets.")
    p.add_argument("--dat", required=True, help="path to BEATDOWN.DAT (for the game palette)")
    p.add_argument("--cti", action="append", required=True, help="path to a .cti file (repeatable)")
    p.add_argument("--out", required=True, help="directory for output PNGs")
    p.add_argument("--entry", type=int, default=4, help="BEATDOWN.DAT palette entry (default 4)")
    args = p.parse_args(argv)

    os.makedirs(args.out, exist_ok=True)
    pal = load_game_palette(args.dat, entry=args.entry)
    for path in args.cti:
        ts = Tileset(path)
        city = os.path.splitext(os.path.basename(path))[0]
        used = sum(1 for t in ts.defs if t.n)
        print(city, "images", ts.n, "defs used", used)
        write(image_atlas(ts, pal), args.out, "cti_%s_images.png" % city)
        write(image_atlas(ts, pal, dark=True), args.out, "cti_%s_images_B.png" % city)
        write(def_atlas(ts, pal), args.out, "cti_%s_defs.png" % city)
    return 0


if __name__ == "__main__":
    sys.exit(main())
