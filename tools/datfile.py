#!/usr/bin/env python3
"""Beatdown resource container (BEATDOWN.DAT, res/alforno.23).

Layout (little endian), header is exactly 1032 bytes:
  0x000 u32 header_size  = 0x408 (1032)  -- doubles as the magic
  0x004 u32 count        (<= 128)
  0x008 u32 size[128]    byte length of each entry (unused slots 0)
  0x208 u32 offset[128]  absolute file offset of each entry

Entries are opaque blobs: in BEATDOWN.DAT they are whole BMP and WAV files,
in alforno.23 they are sprite banks (see sprites.py).

usage:
  datfile.py FILE              list entries
  datfile.py FILE OUTDIR       list and extract entries
  datfile.py --sheet FILE PNG  contact sheet of every BMP entry
"""
import argparse
import os
import struct
import sys

HEADER_SIZE = 0x408
MAX_ENTRIES = 128


def read_index(data):
    hsize, count = struct.unpack_from("<II", data, 0)
    if hsize != HEADER_SIZE or count > MAX_ENTRIES:
        raise ValueError("not a Beatdown container (hsize=%#x count=%d)" % (hsize, count))
    sizes = struct.unpack_from("<%dI" % MAX_ENTRIES, data, 8)
    offs = struct.unpack_from("<%dI" % MAX_ENTRIES, data, 8 + 512)
    return [(offs[i], sizes[i]) for i in range(count)]


def read_container(path):
    data = open(path, "rb").read()
    return [data[o:o + s] for o, s in read_index(data)]


def kind(blob):
    if blob[:2] == b"BM":
        return "bmp"
    if blob[:4] == b"RIFF":
        return "wav"
    return "bin"


def list_entries(path, outdir=None):
    data = open(path, "rb").read()
    idx = read_index(data)
    if outdir:
        os.makedirs(outdir, exist_ok=True)
    for i, (o, s) in enumerate(idx):
        blob = data[o:o + s]
        k = kind(blob)
        extra = ""
        if k == "bmp":
            w, h = struct.unpack_from("<ii", blob, 18)
            extra = "%dx%d" % (w, h)
        elif k == "wav":
            ch, rate = struct.unpack_from("<HI", blob, 22)
            bits = struct.unpack_from("<H", blob, 34)[0]
            extra = "%dHz %dch %dbit" % (rate, ch, bits)
        print("%3d off=%9d size=%8d %s %s" % (i, o, s, k, extra))
        if outdir:
            open(os.path.join(outdir, "%03d.%s" % (i, k)), "wb").write(blob)


def bmp_sheet(path, out, width=1920, thumb=(320, 240)):
    """Contact sheet of every BMP entry (PIL decodes the BMPs as-is)."""
    import io
    from PIL import Image

    ims = [Image.open(io.BytesIO(b)).convert("RGB") for b in read_container(path) if kind(b) == "bmp"]
    x = y = rowh = 0
    pos = []
    for im in ims:
        im.thumbnail(thumb)
        if x + im.width > width:
            x = 0
            y += rowh + 4
            rowh = 0
        pos.append((x, y))
        x += im.width + 4
        rowh = max(rowh, im.height)
    S = Image.new("RGB", (width, y + rowh), (40, 40, 40))
    for im, p in zip(ims, pos):
        S.paste(im, p)
    S.save(out)


def main(argv=None):
    p = argparse.ArgumentParser(description="List or extract a Beatdown resource container.")
    p.add_argument("--sheet", metavar="PNG", help="write a contact sheet of every BMP entry")
    p.add_argument("file", help="path to BEATDOWN.DAT or alforno.23")
    p.add_argument("outdir", nargs="?", help="if set, extract each entry into this directory")
    args = p.parse_args(argv)
    if args.sheet:
        bmp_sheet(args.file, args.sheet)
        print("wrote", os.path.abspath(args.sheet))
    list_entries(args.file, args.outdir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
