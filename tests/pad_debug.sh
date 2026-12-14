#!/bin/bash
# No controller button opens a debug screen unless --debug or BEATDOWN_DEBUG.
set -euo pipefail
bin=$1
data=$2
root=$3
log=$(mktemp)
cleanup() { rm -f "$log"; }
trap cleanup EXIT

fail() {
  echo "$1" >&2
  cat "$log" >&2
  exit 1
}

"$bin" --headless --data "$data" --map maps/sample.map \
  --script "$root/pad_debug.txt" --sim-ticks 60 >"$log" 2>&1 || fail "pad run failed"
if grep -q 'screen input-test' "$log"; then
  fail "input test opened without --debug"
fi
if grep -q 'screen viewer' "$log"; then
  fail "viewer opened without --debug"
fi
if grep -q 'debug overlay' "$log"; then
  fail "debug overlay opened without --debug"
fi
if grep -q 'menu main' "$log"; then
  fail "B closed the map"
fi

"$bin" --headless --data "$data" --map maps/sample.map \
  --script "$root/pad_debug.txt" --debug --sim-ticks 60 >"$log" 2>&1 || fail "debug pad run failed"
if ! grep -q 'screen input-test' "$log"; then
  fail "--debug did not open the input test from B"
fi

"$bin" --headless --data "$data" --map maps/sample.map \
  --script "$root/pad_back.txt" --sim-ticks 8 >"$log" 2>&1 || fail "back run failed"
if ! grep -q 'menu pause' "$log"; then
  fail "Back did not open the pause menu"
fi
if grep -q 'debug overlay' "$log" || grep -q 'screen input-test' "$log"; then
  fail "Back opened a debug screen"
fi

"$bin" --headless --data "$data" --map maps/sample.map \
  --script "$root/pad_back.txt" --debug --sim-ticks 8 >"$log" 2>&1 || fail "debug back run failed"
if ! grep -q 'debug overlay on' "$log"; then
  fail "--debug Back did not toggle the cell overlay"
fi
if grep -q 'screen input-test' "$log"; then
  fail "Back opened the input test"
fi

"$bin" --headless --data "$data" --menu-script "$root/menu_quit.txt" --debug >"$log" 2>&1 \
  || fail "viewer menu run failed"
if ! grep -q 'screen viewer' "$log"; then
  fail "--debug did not open the viewer from the main menu"
fi
if grep -q '^\[beatdown\] quit$' "$log"; then
  fail "the debug viewer row quit the game"
fi

BEATDOWN_DEBUG=1 "$bin" --headless --data "$data" --map maps/sample.map \
  --script "$root/pad_back.txt" --sim-ticks 8 >"$log" 2>&1 || fail "BEATDOWN_DEBUG run failed"
if ! grep -q 'debug overlay on' "$log"; then
  fail "BEATDOWN_DEBUG did not enable the cell overlay"
fi

echo "pad debug ok"
