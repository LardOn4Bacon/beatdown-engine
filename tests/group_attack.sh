#!/bin/bash
# Group attack by slot id, with no cursor and no camera motion.
set -euo pipefail
bin=$1
data=$2
log=$(mktemp)
cleanup() { rm -f "$log"; }
trap cleanup EXIT
"$bin" --headless --data "$data" --map maps/group.map \
  --script "$data/group.txt" --sim-ticks 1 --camera 0,0 >"$log" 2>&1 \
  || { cat "$log" >&2; exit 1; }
grep -q 'attack 32 sent' "$log"
grep -q 'unit 0 .* state 3' "$log"
grep -q 'unit 1 .* state 3' "$log"
grep -q 'unit 2 .* state 3' "$log"
echo group ok
