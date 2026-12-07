#!/usr/bin/env python3
"""Beatdown .map object/unit records, building tables and mission settings.

Spec: docs/formats/map-objects.md. Reads blocks 5, 6, 7 and 11 of a .map
(see map.md) and either prints them or renders the map with every live unit
drawn from res/alforno.23 at its spawn position and facing.

  mapobjects.py dump   --map M1.map [--map ...]
  mapobjects.py render --dat BEATDOWN.DAT --alforno res/alforno.23 \
                       --map M1.map [--cti la.cti] --out DIR [--rings]
"""
import argparse
import os
import struct
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from datfile import read_container
from sprites import load_bank, bank_index
from palette import load_game_palette
from cti import Tileset, to_rgba
from mapfile import MapFile, GRID

SUB = 33                    # world sub-units per cell
RECORDS = 216
GANG_RECORDS = 32           # records 0..127: 32 per gang, gang = index // 32
GANGS = ["red", "yellow", "blue", "green", "neutral"]
GANG_RGB = [(255, 40, 40), (255, 230, 0), (60, 120, 255), (40, 220, 60), (230, 230, 230)]
UNUSED = 0xFE               # state byte of an empty record


class Unit:
    """One 164-byte record. Field names follow docs/formats/map-objects.md."""

    def __init__(self, index, raw):
        self.index = index
        self.raw = raw
        self.id, self.x, self.y, self.dest_x, self.dest_y = struct.unpack_from("<5H", raw, 0)
        self.order = raw[0x21]
        self.state = raw[0x22]
        self.owner = raw[0x24]
        self.byte_26 = raw[0x26]
        self.byte_2c = raw[0x2c]
        self.money, self.value = struct.unpack_from("<2H", raw, 0x30)
        self.hp, self.max_hp = struct.unpack_from("<2H", raw, 0x36)
        self.waypoints = struct.unpack_from("<10I", raw, 0x44)
        self.waits = struct.unpack_from("<10H", raw, 0x6c)
        self.n_waypoints = raw[0x80]
        self.loop = raw[0x81]
        self.type = raw[0x8c]
        self.dir = raw[0x8d]
        self.frame = raw[0x8f]

    @property
    def used(self):
        return self.state < UNUSED

    @property
    def cell(self):
        return self.x // SUB, self.y // SUB

    def bank(self):
        """alforno.23 bank: gangs 0..3 use banks owner*10 + type (types 0..9);
        owner 4 (neutral) uses types 10..17 = banks 40..47."""
        if self.owner == 4:
            return 30 + self.type
        return self.owner * 10 + self.type

    def route(self):
        n = min(self.n_waypoints, 10)
        return [(w % GRID, w // GRID, t) for w, t in zip(self.waypoints[:n], self.waits[:n])]


def units(m):
    return [Unit(i, r) for i, r in enumerate(m.objects)]


def rect_list(block, limit=64):
    """Blocks R and S: (left, top, right, bottom) i32 in cells; ends at left <= 0."""
    out = []
    for i in range(limit):
        r = struct.unpack_from("<4i", block, 16 * i)
        if r[0] <= 0:
            break
        out.append(r)
    return out


def building_kinds(block_s):
    rects = rect_list(block_s, 60)
    return list(zip(rects, block_s[0x3c0:0x3c0 + len(rects)]))


class Settings:
    """The 52-byte mission settings block (map.md block 11)."""

    def __init__(self, raw):
        self.raw = raw
        self.eliminate = raw[0x00]
        self.eliminate_gang = list(raw[0x02:0x06])
        self.kill_count = raw[0x06]
        self.kill_targets = list(raw[0x08:0x0a])
        self.protect = raw[0x10]
        self.protect_target = raw[0x12]
        self.reach_gang, self.reach_x, self.reach_y = raw[0x1a], raw[0x1b], raw[0x1c]
        self.night = raw[0x20]
        self.cd_track = struct.unpack_from("<I", raw, 0x24)[0]

    def describe(self):
        s = []
        if self.eliminate:
            s.append("eliminate %s" % "+".join(GANGS[g] for g in range(4) if self.eliminate_gang[g]))
        if self.kill_count:
            s.append("kill record(s) %s" % self.kill_targets[:self.kill_count])
        if self.protect:
            s.append("ends when record %d dies" % self.protect_target)
        if self.reach_x:
            s.append("%s wins on reaching cell (%d,%d)" % (GANGS[self.reach_gang], self.reach_x, self.reach_y))
        s.append("night" if self.night else "day")
        s.append("cd track %d" % self.cd_track if self.cd_track >= 2 else "random cd track")
        return "; ".join(s)


def dump(path):
    m = MapFile(path)
    print("== %s %r %dx%d" % (os.path.basename(path), m.title, m.w, m.h))
    print("  settings:", Settings(m.flags).describe())
    print("  buildings:", " ".join("(%d,%d)-(%d,%d):k%d" % (*r, k) for r, k in building_kinds(m.block2)))
    for u in units(m):
        if not u.used:
            continue
        print("  #%3d %-7s type %2d bank %2d cell %3d,%3d dir %d hp %d/%d money %d value %d%s%s" % (
            u.index, GANGS[u.owner] if u.owner < 5 else u.owner, u.type, u.bank(), u.cell[0], u.cell[1],
            u.dir, u.hp, u.max_hp, u.money, u.value,
            " route %s" % u.route() if u.n_waypoints else "", " loop" if u.loop else ""))


class Banks:
    def __init__(self, alforno_path, pal):
        self.raw = read_container(alforno_path)
        self.pal = pal
        self.cache = {}

    def image(self, bank, anim, d, f):
        key = (bank, anim, d, f)
        if key not in self.cache:
            frames = load_bank(self.raw[bank]) if ("bank", bank) not in self.cache else self.cache[("bank", bank)]
            self.cache[("bank", bank)] = frames
            fr = frames[bank_index(anim, d, f)] or frames[bank_index(anim, d, 0)]
            im = None
            if fr:
                w, h, px = fr
                im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
                im.putdata([(*self.pal[v], 255) if v >= 0 else (0, 0, 0, 0) for v in px])
            self.cache[key] = im
        return self.cache[key]


# Where the 84x90 frame sits relative to the unit position. The feet of the
# standing frames are near (42, 70). GUESS: the exact game anchor is in the
# unit blit at 0x41f640 and is not fully traced; see map-objects.md.
FOOT_X, FOOT_Y = 42, 70


def render_with_units(m, ts, pal, banks, rings=False):
    """Map render (same order as map.md) with units queued in pass 1, before the
    pass-1 layers of the cell they stand in, as the view builder does."""
    nx, ny = m.w, m.h
    ox = ny * 32 + 64
    oy = 260
    W = (nx + ny) * 32 + 128
    H = (nx + ny) * 24 + oy + 64
    out = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    dr = ImageDraw.Draw(out)
    by_cell = {}
    for u in units(m):
        if u.used:
            by_cell.setdefault(u.cell, []).append(u)
    cache = {}

    def tile(img):
        if img not in cache:
            f = ts.image(img)
            cache[img] = to_rgba(f, pal) if f else None
        return cache[img]

    for pa in range(6):
        for s in range(nx + ny - 1):
            for x in range(max(0, s - ny + 1), min(nx, s + 1)):
                y = s - x
                td = ts.defs[m.cell(x, y)]
                sx = (x - y) * 32 + ox
                sy = (x + y) * 24 + oy
                if pa == 1:
                    for u in sorted(by_cell.get((x, y), []), key=lambda u: (u.x + u.y, u.x)):
                        fx, fy = u.x / SUB, u.y / SUB
                        cx = (fx - fy) * 32 + ox
                        cy = (fx + fy) * 24 + oy - td.unit_dy
                        if rings:
                            dr.ellipse((cx - 14, cy - 6, cx + 14, cy + 6), outline=GANG_RGB[min(u.owner, 4)], width=2)
                        im = banks.image(u.bank(), 0, u.dir & 7, u.frame & 7)
                        if im:
                            out.alpha_composite(im, (int(cx - FOOT_X), int(cy - FOOT_Y)))
                for L in td.layers:
                    if L.pass_ != pa:
                        continue
                    im = tile(L.image)
                    if im:
                        out.alpha_composite(im, (sx + L.xoff, sy - L.yoff))
    return out.convert("RGB")


def main(argv=None):
    p = argparse.ArgumentParser(description="Dump or render Beatdown map units.")
    p.add_argument("cmd", choices=["dump", "render"])
    p.add_argument("--map", action="append", required=True, help="path to a .map (repeatable)")
    p.add_argument("--dat", help="BEATDOWN.DAT, for the palette (render)")
    p.add_argument("--alforno", help="res/alforno.23 (render)")
    p.add_argument("--cti", help="city .cti (default: <city>.cti next to the map)")
    p.add_argument("--out", help="output directory (render)")
    p.add_argument("--rings", action="store_true", help="draw an owner-coloured ring at each unit position")
    p.add_argument("--entry", type=int, default=4, help="BEATDOWN.DAT palette entry (default 4)")
    a = p.parse_args(argv)
    if a.cmd == "dump":
        for path in a.map:
            dump(path)
        return 0
    if not (a.dat and a.alforno and a.out):
        p.error("render needs --dat, --alforno and --out")
    os.makedirs(a.out, exist_ok=True)
    pal = load_game_palette(a.dat, entry=a.entry)
    banks = Banks(a.alforno, pal)
    for path in a.map:
        m = MapFile(path)
        cti_path = a.cti or m.default_cti_path()
        if not cti_path:
            p.error("no .cti for %r (pass --cti)" % m.tileset_name)
        im = render_with_units(m, Tileset(cti_path), pal, banks, a.rings)
        name = os.path.splitext(os.path.basename(path))[0]
        for suffix, img in (("", im), ("_small", None)):
            if img is None:
                img = im.copy()
                img.thumbnail((2400, 2400))
            out = os.path.join(a.out, "map_%s_units%s.png" % (name, suffix))
            img.save(out)
            print("wrote", out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
