#!/bin/bash
# Headless fight fixture. Synthetic map, controller script, fixed sim ticks.
set -euo pipefail
bin=$1
data=$2
kind=$3
out=$4
cam=$(tr -d '[:space:]' < "$data/fight-camera.txt")
ticks=80
script="$data/kill.txt"
map=maps/kill.map
extra=()
case "$kind" in
  kill)
    ticks=80
    script="$data/kill.txt"
    map=maps/kill.map
    extra=(--debug-log 40)
    ;;
  molotov)
    ticks=200
    script="$data/molotov.txt"
    map=maps/molotov.map
    ;;
  ai)
    ticks=8
    script="$data/ai.txt"
    map=maps/ai.map
    ;;
  economy)
    ticks=940
    script="$data/economy.txt"
    map=maps/economy.map
    ;;
  bench)
    log=$(mktemp)
    "$bin" --headless --data "$data" --map maps/ai.map --bench 4 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    grep -q 'combat bench' "$log"
    grep -q 'ai=' "$log"
    rm -f "$log"
    echo bench ok
    exit 0
    ;;
  *)
    echo "unknown fight kind $kind" >&2
    exit 2
    ;;
esac
log=$(mktemp)
"$bin" --headless --base 640x480 --units on \
  --data "$data" --map "$map" \
  --camera "$cam" --script "$script" \
  --sim-ticks "$ticks" "${extra[@]}" \
  --screenshot "$out" >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
od -An -t x1 -N 8 "$out" | grep -q '89 50 4e 47'
python3 - "$kind" "$log" <<'PY'
import sys
kind, path = sys.argv[1], sys.argv[2]
text = open(path, encoding="utf-8", errors="replace").read()
lines = [line for line in text.splitlines() if "unit " in line and " hp " in line]

def field(line, name):
    parts = line.split()
    for i, part in enumerate(parts):
        if part == name and i + 1 < len(parts):
            return parts[i + 1]
    raise AssertionError(line)

def unit(slot):
    hits = [line for line in lines if line.split()[1] == str(slot) or f"unit {slot} " in line]
    # Log prefix: [beatdown] unit SLOT
    hits = [line for line in lines if f"unit {slot} " in line]
    assert hits, text
    return hits[-1]

if kind == "kill":
    row = unit(32)
    assert int(field(row, "hp")) <= 0, row
    assert int(field(row, "state")) >= 0x16, row
    assert "selected " in row
elif kind == "molotov":
    sim = [line for line in text.splitlines() if "sim now=" in line][-1]
    bombs = int(sim.split("bombs=")[1].split()[0])
    assert bombs >= 1, sim
    row = unit(132)
    assert int(field(row, "hp")) < 40, row
elif kind == "ai":
    row = unit(32)
    assert int(field(row, "order")) == 0x12, row
elif kind == "economy":
    row = unit(128)
    assert int(field(row, "cash")) == 15, row
else:
    raise SystemExit("bad kind")
print(kind, "ok")
PY
rm -f "$log"
