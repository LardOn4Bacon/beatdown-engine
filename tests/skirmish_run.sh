#!/bin/bash
# Headless skirmish. Synthetic fixtures only.
set -euo pipefail
bin=$1
data=$2
log=$(mktemp)
same_a=$(mktemp)
same_b=$(mktemp)
other=$(mktemp)
camp_a=$(mktemp)
camp_b=$(mktemp)
cleanup() { rm -f "$log" "$same_a" "$same_b" "$other" "$camp_a" "$camp_b"; }
trap cleanup EXIT

run() {
  local out=$1
  shift
  "$bin" --headless --data "$data" "$@" >"$out" 2>&1 || { cat "$out" >&2; exit 1; }
}

run "$log" --mission maps/mpauto.map --skirmish-opponents 1 --skirmish-ai steady --seed 1 \
  --autoplay --sim-ticks 500
grep -q 'skirmish seed=1' "$log"
grep -q 'opponents=1' "$log"
grep -q 'kept=1' "$log"
grep -q 'ai_player=1' "$log"
grep -q 'session=2' "$log"
grep -q 'cash red=10 yellow=20' "$log"
grep -q 'wipe=0100' "$log"
grep -q 'result lose' "$log"
grep -q 'menu result' "$log"

run "$log" --mission maps/mpwin.map --skirmish-opponents 1 --skirmish-ai steady --seed 1 \
  --autoplay --sim-ticks 500
grep -q 'skirmish seed=1' "$log"
grep -q 'result win' "$log"
grep -q 'menu result' "$log"
grep -q 'cash red=11 yellow=21' "$log"

run "$log" --mission maps/mpauto.map --skirmish-opponents 0 --seed 4 --sim-ticks 260
grep -q 'kept=0' "$log"
grep -q 'session=1' "$log"
grep -q 'ai_player=0' "$log"
grep -q 'result win' "$log"
grep -q 'menu result' "$log"

run "$same_a" --mission maps/mpauto.map --skirmish-opponents 1 --skirmish-ai wild --seed 11 \
  --autoplay --sim-ticks 48
run "$same_b" --mission maps/mpauto.map --skirmish-opponents 1 --skirmish-ai wild --seed 11 \
  --autoplay --sim-ticks 48
run "$other" --mission maps/mpauto.map --skirmish-opponents 1 --skirmish-ai wild --seed 12 \
  --autoplay --sim-ticks 48
hash_of() { grep 'skirmish-ai ' "$1" | sha256sum | awk '{print $1}'; }
ha=$(hash_of "$same_a")
hb=$(hash_of "$same_b")
hc=$(hash_of "$other")
if [ "$ha" != "$hb" ]; then
  echo "same skirmish seed produced different logs" >&2
  exit 1
fi
if [ "$ha" = "$hc" ]; then
  echo "different skirmish seeds produced the same decisions" >&2
  exit 1
fi
grep -q 'skirmish-ai personality' "$same_a"

run "$camp_a" --mission m1 --seed 3 --sim-ticks 2
run "$camp_b" --mission m1 --seed 9 --sim-ticks 2
grep -q 'result win tick=1' "$camp_a"
grep -q 'result win tick=1' "$camp_b"
grep -q 'seed ignored: campaign stays on the fixed sim seed' "$camp_a"
if grep -q 'skirmish seed=' "$camp_a"; then
  echo "campaign run logged a skirmish seed" >&2
  exit 1
fi
# diffutils is not in the Fedora aarch64 build image.
camp_lines_a=$(grep -E 'result |objective |gangs |cash ' "$camp_a")
camp_lines_b=$(grep -E 'result |objective |gangs |cash ' "$camp_b")
if [ "$camp_lines_a" != "$camp_lines_b" ]; then
  echo "campaign logs differ under --seed" >&2
  printf '%s\n' "$camp_lines_a" >&2
  printf '%s\n' "$camp_lines_b" >&2
  exit 1
fi

here=$(cd "$(dirname "$0")" && pwd)
run "$log" --menu-script "$here/menu_skirmish.txt"
grep -q 'skirmish opponents=3' "$log"
grep -q 'skirmish ai=wild' "$log"
grep -q 'variance=wild' "$log"
grep -q 'menu briefing' "$log"

run "$log" --menu-script "$here/menu_skirmish_back.txt"
awk '
  /menu skirmish/ { seen = 1 }
  seen && /menu main/ { back = 1 }
  END { exit back ? 0 : 1 }
' "$log"

echo "skirmish ok"
