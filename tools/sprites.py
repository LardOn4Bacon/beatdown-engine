#!/usr/bin/env python3
"""Beatdown RLE sprite frames: res/alforno.23 banks and res/*.csp effect files.

Frame record:
  u16 size                 bytes that follow (0 = empty slot, no frame)
  u16 row_off[H]           offset of each row's code stream, relative to the
                           first byte after the table (rows may share streams)
  u8  codes[...]           per row, until a 0x00 byte:
                             0x00          end of row
                             0x80|n        skip n transparent pixels (n 1..127)
                             n (1..127)    n literal palette indices follow

Width W is not stored; every row sums to W. Height H is not stored either; it
is fixed per file (84x90 for alforno.23 / blood*.csp, 32x35 for molotov.csp)
and is recovered here by finding the H for which every row decodes to the
same width.

alforno.23: container (see datfile.py) of 48 banks, each 768 frame records
back to back. Record k = slot*128 + dir*16 + frame*2 + layer.

*.csp: u16 records-per-group, then frame records back to back.

usage:
  sprites.py --dat BEATDOWN.DAT --alforno alforno.23 --out DIR
  sprites.py --dat BEATDOWN.DAT --csp blood.csp --csp molotov.csp --out DIR
"""
import argparse
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from datfile import read_container
from palette import load_game_palette

SLOTS, DIRS, FRAMES, LAYERS = 6, 8, 8, 2
DEFAULT_BANK_HEIGHT = 90

# Frame sizes are constants in the exe, not stored in the files.
# alforno.23, blood.csp, bloodspt.csp: 84x90 (0x41f640). molotov.csp: 32x35 (0x40b820).
CSP_SIZES = {"blood": (84, 90), "bloodspt": (84, 90), "molotov": (32, 35)}

# Action slot names (state -> slot map at 0x41f0f0; draw at 0x41f2b0).
SLOT_NAMES = ("idle", "walk", "attack", "walk_alt", "death", "death_composite")
# Direction index -> screen direction (0x41ece0 mapping, checked against the art).
DIR_NAMES = ("down_right", "down", "down_left", "left", "up_left", "up", "up_right", "right")


def split_records(blob, start=0):
    recs, p = [], start
    while p + 2 <= len(blob):
        n = struct.unpack_from("<H", blob, p)[0]
        recs.append(blob[p + 2:p + 2 + n])
        p += 2 + n
    if p != len(blob):
        raise ValueError("record chain overran: %d != %d" % (p, len(blob)))
    return recs


def _row_width(body, p):
    w = 0
    while True:
        c = body[p]
        p += 1
        if c == 0:
            return w
        if c & 0x80:
            w += c & 0x7F
        else:
            w += c
            p += c


def guess_height(body, hmax=400):
    for h in range(2, min(hmax, len(body) // 2)):
        tab = struct.unpack_from("<%dH" % h, body, 0)
        ds = 2 * h
        try:
            ws = {_row_width(body, ds + o) for o in tab}
        except IndexError:
            continue
        if len(ws) == 1:
            return h, ws.pop()
    raise ValueError("no consistent height")


def decode(body, h, w=None):
    """Return (w, h, pixels) with pixels a list of ints, -1 = transparent."""
    tab = struct.unpack_from("<%dH" % h, body, 0)
    ds = 2 * h
    rows = []
    for o in tab:
        p = ds + o
        row = []
        while True:
            c = body[p]
            p += 1
            if c == 0:
                break
            if c & 0x80:
                row.extend([-1] * (c & 0x7F))
            else:
                row.extend(body[p:p + c])
                p += c
        rows.append(row)
    w = w or len(rows[0])
    if any(len(r) != w for r in rows):
        raise ValueError("ragged rows")
    return w, h, [v for r in rows for v in r]


def to_image(w, h, px, pal, bg=(255, 0, 255)):
    im = Image.new("RGB", (w, h), bg)
    im.putdata([pal[v] if v >= 0 else bg for v in px])
    return im


def sheet(frames, cols, pal, scale=1, bg=(255, 0, 255)):
    """frames: list of (w, h, px) or None."""
    nonempty = [f for f in frames if f]
    if not nonempty:
        raise ValueError("no frames to draw")
    fw = max(f[0] for f in nonempty)
    fh = max(f[1] for f in nonempty)
    rows = (len(frames) + cols - 1) // cols
    S = Image.new("RGB", (cols * (fw + 1), rows * (fh + 1)), (40, 40, 40))
    for i, f in enumerate(frames):
        if not f:
            continue
        S.paste(to_image(*f, pal, bg), ((i % cols) * (fw + 1), (i // cols) * (fh + 1)))
    if scale != 1:
        S = S.resize((S.width * scale, S.height * scale), Image.NEAREST)
    return S


def load_bank(blob, h=DEFAULT_BANK_HEIGHT):
    return [decode(b, h) if b else None for b in split_records(blob)]


def load_csp(path):
    data = open(path, "rb").read()
    hdr = struct.unpack_from("<H", data, 0)[0]
    recs = split_records(data, 2)
    known = CSP_SIZES.get(os.path.splitext(os.path.basename(path))[0].lower())
    if known:
        w, h = known
    else:
        h, w = guess_height(next(b for b in recs if b))
    return hdr, [decode(b, h, w) if b else None for b in recs]


def bank_index(slot, d, f, layer=0):
    return slot * 128 + d * 16 + f * 2 + layer


def bank_sheet(frames, pal, layer=0, scale=1):
    grid = []
    for s in range(SLOTS):
        for d in range(DIRS):
            grid.extend(frames[bank_index(s, d, f, layer)] for f in range(FRAMES))
    return sheet(grid, FRAMES, pal, scale)


def first_pose(frames, d):
    for s in range(SLOTS):
        f = frames[bank_index(s, d, 0)]
        if f:
            return f
    return None


def write(im, outdir, name):
    path = os.path.join(outdir, name)
    im.save(path)
    print("wrote", os.path.abspath(path))


def main(argv=None):
    p = argparse.ArgumentParser(description="Render Beatdown RLE sprite banks and .csp effects.")
    p.add_argument("--dat", required=True, help="path to BEATDOWN.DAT (for the game palette)")
    p.add_argument("--alforno", help="path to res/alforno.23")
    p.add_argument("--csp", action="append", default=[], help="path to a .csp file (repeatable)")
    p.add_argument("--out", required=True, help="directory for output PNGs")
    p.add_argument("--bank", type=int, action="append", default=[],
                   help="also write a per-slot sheet for this bank index (repeatable)")
    p.add_argument("--entry", type=int, default=4, help="BEATDOWN.DAT palette entry (default 4)")
    args = p.parse_args(argv)
    if not args.alforno and not args.csp:
        p.error("need --alforno and/or at least one --csp")

    os.makedirs(args.out, exist_ok=True)
    pal = load_game_palette(args.dat, entry=args.entry)

    if args.alforno:
        banks = read_container(args.alforno)
        allb = [load_bank(b) for b in banks]
        grid = []
        for fr in allb:
            grid.extend(first_pose(fr, d) for d in range(DIRS))
        write(sheet(grid, 16, pal), args.out, "sprites_alforno_sheet.png")
        which = args.bank or [0]
        for bi in which:
            fr = allb[bi]
            write(bank_sheet(fr, pal), args.out, "alforno_bank%02d_by_slot.png" % bi)
            strip = [fr[bank_index(0, 2, f)] for f in range(FRAMES)]
            strip += [fr[bank_index(0, 2, f, 1)] for f in range(FRAMES)]
            if any(strip):
                write(sheet(strip, 8, pal, scale=3), args.out,
                      "alforno_bank%02d_slot0_dir2_strip.png" % bi)
            death = [fr[bank_index(4, 0, f)] for f in range(FRAMES)]
            if any(death):
                write(sheet(death, 8, pal, scale=3), args.out,
                      "alforno_bank%02d_slot4_dir0_death_strip.png" % bi)
            print("bank", bi, "frames", len(fr), "nonempty", sum(1 for f in fr if f))

    for path in args.csp:
        hdr, fr = load_csp(path)
        name = os.path.splitext(os.path.basename(path))[0]
        write(sheet(fr, 8, pal, scale=2), args.out, "csp_%s.png" % name)
        size = fr[0][:2] if fr and fr[0] else "?"
        print(name, "hdr", hdr, "frames", len(fr), "size", size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
