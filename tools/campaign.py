#!/usr/bin/env python3
"""Beatdown res/beatdown.cfg and the campaign file it names (res/beatdown.cpg).

Specs: docs/formats/cfg.md and docs/formats/cpg.md. Prints the config keys,
then the campaign table with each mission resolved to its .map, title, city
and win/lose settings.

  campaign.py --game GAME_DIR          (the folder holding beatdown.exe, res/, maps/)
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mapfile import MapFile
from mapobjects import Settings

MISSING = "err"     # default string the exe passes to GetPrivateProfileStringA


def read_ini(path):
    """Minimal INI reader with the Win32 profile rules the game relies on:
    section and key names are case-insensitive, values are trimmed, the first
    occurrence of a key wins."""
    out = {}
    section = None
    with open(path, "rb") as f:
        for line in f.read().decode("latin1").splitlines():
            line = line.strip()
            if not line or line.startswith(";"):
                continue
            if line.startswith("[") and "]" in line:
                section = line[1:line.index("]")].strip().lower()
                out.setdefault(section, {})
            elif "=" in line and section is not None:
                k, v = line.split("=", 1)
                out[section].setdefault(k.strip().lower(), v.strip())
    return out


def find_ci(root, rel):
    """Resolve a relative path the way Windows would (case-insensitive)."""
    cur = root
    for part in rel.replace("\\", "/").split("/"):
        if not part:
            continue
        names = os.listdir(cur) if os.path.isdir(cur) else []
        hit = next((n for n in names if n.lower() == part.lower()), None)
        if hit is None:
            return None
        cur = os.path.join(cur, hit)
    return cur


def campaign_table(game):
    cfg = read_ini(os.path.join(game, "res", "beatdown.cfg"))
    cpg_name = cfg.get("system", {}).get("campaign", MISSING)
    if cpg_name == MISSING:
        raise SystemExit("beatdown.cfg has no [SYSTEM] Campaign= key")
    cpg = read_ini(os.path.join(game, "res", cpg_name))
    camp = cpg.get("campaign", {})
    rows = []
    n = 1
    while True:                     # the exe asks for m<N> until the key is missing
        rel = camp.get("m%d" % n, MISSING)
        if rel == MISSING:
            break
        rows.append((n, rel, find_ci(game, rel)))
        n += 1
    return cfg, cpg_name, camp, rows


def main(argv=None):
    p = argparse.ArgumentParser(description="Print the Beatdown campaign table.")
    p.add_argument("--game", required=True, help="game folder (holds res/ and maps/)")
    a = p.parse_args(argv)
    cfg, cpg_name, camp, rows = campaign_table(a.game)
    print("beatdown.cfg:")
    for sec, kv in cfg.items():
        for k, v in kv.items():
            print("  [%s] %s = %r" % (sec, k, v))
    print("%s: numMission = %s (not read by the exe), %d m<N> keys found" % (
        cpg_name, camp.get("nummission", "-"), len(rows)))
    for n, rel, path in rows:
        if not path:
            print("  m%-2d %-16s MISSING FILE" % (n, rel))
            continue
        m = MapFile(path)
        print("  m%-2d %-16s %-8s %3dx%-3d %-44r %s" % (
            n, rel, m.city, m.w, m.h, m.title, Settings(m.flags).describe()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
