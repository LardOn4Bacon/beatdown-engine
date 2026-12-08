#!/bin/bash
# debug kill is headless --script only, and it uses the normal death path.
set -euo pipefail
bin=$1
data=$2
script=$3
log=$(mktemp)
cleanup() { rm -f "$log"; }
trap cleanup EXIT

"$bin" --headless --data "$data" --map maps/group.map \
  --script "$script" --sim-ticks 2 --camera 0,0 >"$log" 2>&1 \
  || { cat "$log" >&2; exit 1; }
grep -q 'debug kill 32' "$log"
grep -q 'unit 32 .* state 22 .* hp 0' "$log" || grep -q 'unit 32 .* hp 0' "$log"
# The line must name the debug verb, not a player kill.
if grep -E '\[beatdown\] kill 32' "$log"; then
  echo "debug kill was logged as a player action" >&2
  exit 1
fi

set +e
"$bin" --data "$data" --map maps/group.map --script "$script" --frames 1 >"$log" 2>&1
code=$?
set -e
if [ "$code" -eq 0 ]; then
  echo "kill without --headless was accepted" >&2
  cat "$log" >&2
  exit 1
fi
grep -q 'kill is only valid with --headless and --script' "$log"

set +e
"$bin" --headless --data "$data" --menu-script "$script" --frames 1 >"$log" 2>&1
code=$?
set -e
if [ "$code" -eq 0 ]; then
  echo "kill in a menu script was accepted" >&2
  cat "$log" >&2
  exit 1
fi
grep -q 'kill is only valid with --headless and --script' "$log"
echo debug-kill ok
