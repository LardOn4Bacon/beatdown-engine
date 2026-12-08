#!/bin/bash
# Headless mission, campaign, and menu hooks. Synthetic fixtures only.
set -euo pipefail
bin=$1
data=$2
kind=$3
progress=$4
menu_script=${5:-}
log=$(mktemp)
cleanup() { rm -f "$log"; }
trap cleanup EXIT

case "$kind" in
  win)
    rm -f "$progress"
    BEATDOWN_PROGRESS="$progress" "$bin" --headless --data "$data" --mission m1 --sim-ticks 2 >"$log" 2>&1 \
      || { cat "$log" >&2; exit 1; }
    grep -q 'objectives eliminate=0 wipe=0000 kill=0' "$log"
    grep -q 'gangs red=1 yellow=0' "$log"
    grep -q 'cash red=25' "$log"
    grep -q 'triggers eliminate=0 kill=0 protect=0 reach=1' "$log"
    grep -q 'result win tick=1' "$log"
    grep -q 'campaign advance next=2' "$log"
    grep -q '^next 2$' "$progress" || grep -q 'next 2' "$progress"
    ;;
  lose)
    rm -f "$progress"
    BEATDOWN_PROGRESS="$progress" "$bin" --headless --data "$data" --mission m2 --sim-ticks 2 >"$log" 2>&1 \
      || { cat "$log" >&2; exit 1; }
    grep -q 'result lose tick=1' "$log"
    grep -q 'reach_gang=1' "$log"
    if [ -f "$progress" ]; then
      echo "a loss must not write campaign progress" >&2
      exit 1
    fi
    ;;
  menu)
    rm -f "$progress"
    BEATDOWN_PROGRESS="$progress" "$bin" --headless --data "$data" \
      --menu-script "$menu_script" >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    grep -q 'menu briefing' "$log"
    grep -q 'mission maps/m1.map' "$log"
    grep -q 'result win tick=1' "$log"
    grep -q 'campaign advance next=2' "$log"
    ;;
  *)
    echo "unknown mission kind $kind" >&2
    exit 2
    ;;
esac
echo "$kind ok"
