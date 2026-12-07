#!/usr/bin/env python3
"""Print the Beatdown unit-type table from the user's own beatdown.exe.

The table lives in the exe's .data section at virtual address 0x433d50:
18 rows (unit types 0-17) of 26 bytes. This tool finds the file offset from
the PE section headers (it does not assume one), reads the rows, and prints
them with the column names from docs/rules/units.md. Nothing from the game is
stored in this file.

usage: unittypes.py beatdown.exe [--json]
"""
import json
import struct
import sys

TABLE_VA = 0x433D50
ROWS = 18
ROW_SIZE = 26

# (name, byte offset in row, struct format)
COLUMNS = [
    ("think_ms", 0x00, "<H"),       # attack frame period too
    ("walk_frame_ms", 0x02, "<H"),
    ("run_frame_ms", 0x04, "<H"),
    ("idle_frame_ms", 0x06, "<H"),
    ("walk_step_ms", 0x08, "<H"),
    ("run_step_ms", 0x0A, "<H"),
    ("idle_pause_ms", 0x0C, "<H"),
    ("pad_0e", 0x0E, "<B"),
    ("attack_class", 0x0F, "<B"),
    ("defense", 0x10, "<B"),
    ("const_11", 0x11, "<B"),
    ("attack", 0x12, "<H"),
    ("max_hp", 0x14, "<H"),
    ("word_16", 0x16, "<H"),
    ("cash_cap", 0x18, "<H"),
]

NAMES = {
    0: "O.G.", 1: "The Don", 2: "Queen B", 3: "Illinator", 4: "Cappa",
    5: "Shorty", 6: "Shredda", 7: "Thug", 8: "Pipeguy", 9: "Gunman",
    10: "neutral 10 (guess: ammo clerk)", 11: "pedestrian A",
    12: "pedestrian B", 13: "pedestrian C", 14: "hooker",
    15: "neutral 15 (guess: store clerk)", 16: "cop",
    17: "neutral 17 (guess: chemist)",
}


def va_to_offset(exe, va):
    if exe[:2] != b"MZ":
        raise ValueError("not an MZ/PE file")
    pe = struct.unpack_from("<I", exe, 0x3C)[0]
    if exe[pe:pe + 4] != b"PE\0\0":
        raise ValueError("no PE header")
    nsec = struct.unpack_from("<H", exe, pe + 6)[0]
    optsize = struct.unpack_from("<H", exe, pe + 20)[0]
    opt = pe + 24
    base = struct.unpack_from("<I", exe, opt + 28)[0]
    sec = opt + optsize
    rva = va - base
    for i in range(nsec):
        s = sec + 40 * i
        name = exe[s:s + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", exe, s + 8)
        if vaddr <= rva < vaddr + max(vsize, rsize):
            if rva - vaddr >= rsize:
                raise ValueError("VA %#x is in uninitialised data of %s" % (va, name))
            return rptr + (rva - vaddr), name
    raise ValueError("VA %#x not in any section" % va)


def read_table(exe):
    off, sec = va_to_offset(exe, TABLE_VA)
    rows = []
    for t in range(ROWS):
        r = off + t * ROW_SIZE
        row = {"type": t, "name": NAMES[t]}
        for name, o, fmt in COLUMNS:
            row[name] = struct.unpack_from(fmt, exe, r + o)[0]
        rows.append(row)
    # sanity check: byte 0x11 is the same in every row, classes are 0-7
    if len({r["const_11"] for r in rows}) != 1 or max(r["attack_class"] for r in rows) > 7:
        raise ValueError("table at %#x does not look like the unit-type table" % TABLE_VA)
    return off, sec, rows


def main(argv=None):
    argv = sys.argv if argv is None else argv
    if len(argv) < 2 or argv[1] in ("-h", "--help"):
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    exe = open(argv[1], "rb").read()
    off, sec, rows = read_table(exe)
    if "--json" in argv:
        print(json.dumps(rows, indent=1))
        return 0
    print("unit-type table: VA %#x = file offset %#x (%s)" % (TABLE_VA, off, sec))
    cols = ["type"] + [c[0] for c in COLUMNS if c[0] not in ("pad_0e", "const_11", "word_16")]
    print(" ".join("%13s" % c for c in cols) + "  name")
    for r in rows:
        print(" ".join("%13d" % r[c] for c in cols) + "  " + r["name"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
