#!/bin/bash
# Esc/pause keeps the mission track. It does not start the menu track.
set -euo pipefail
bin=$1
fixtures=$2
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
cp -a "$fixtures/." "$root/data/"
python3 - "$root/data/maps/sample.map" << 'PY'
import sys
path = sys.argv[1]
data = bytearray(open(path, "rb").read())
if len(data) < 52:
    raise SystemExit("map is shorter than the settings block")
data[len(data) - 52 + 0x24] = 7
open(path, "wb").write(data)
PY
mkdir -p "$root/music"
python3 - "$root/music" << 'PY'
import sys, wave
root = sys.argv[1]
def tone(name):
    with wave.open(root + "/" + name, "w") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(22050)
        out.writeframes(b"\x00\x00" * 22050)
tone("TRACK02.WAV")
tone("TRACK07.WAV")
PY
printf '16 button start down\n32 button start up\n200 button start down\n216 button start up\n' > "$root/pause.txt"
log=$root/log.txt
"$bin" --headless --units off --data "$root/data" --map maps/sample.map \
  --music "$root/music" --script "$root/pause.txt" >"$log" 2>&1
if ! grep -q 'menu pause' "$log"; then
  echo "pause menu did not open" >&2
  cat "$log" >&2
  exit 1
fi
if grep -q 'TRACK02' "$log"; then
  echo "pause switched to the menu track" >&2
  cat "$log" >&2
  exit 1
fi
plays=$(grep -c 'music play TRACK07.WAV' "$log" || true)
if [ "$plays" -ne 1 ]; then
  echo "mission track should start once and keep playing, saw $plays" >&2
  cat "$log" >&2
  exit 1
fi
echo "pause music ok"
