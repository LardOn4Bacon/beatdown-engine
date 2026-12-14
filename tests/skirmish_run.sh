#!/bin/bash
# Headless skirmish hooks. Synthetic fixtures only.
set -euo pipefail
bin=$1
data=$2
kind=$3
log=$(mktemp)
cleanup() { rm -f "$log"; }
trap cleanup EXIT

ai_lines() {
  grep 'skirmish-ai ' "$1" || true
}

need() {
  if ! grep -q "$1" "$log"; then
    echo "missing: $1" >&2
    cat "$log" >&2
    exit 1
  fi
}

need_re() {
  if ! grep -E -q "$1" "$log"; then
    echo "missing: $1" >&2
    cat "$log" >&2
    exit 1
  fi
}

case "$kind" in
  spec)
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --skirmish-opponents 0 --seed 4 --sim-ticks 260 >"$log" 2>&1 \
      || { cat "$log" >&2; exit 1; }
    need 'skirmish setup opponents=0'
    need 'deviation=0'
    need 'skirmish seed=4'
    need 'cash red=4000'
    need 'yellow=3700'
    need 'end screen WIN'
    need 'result win tick=250'
    ;;
  auto)
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict mixed --seed 1 \
      --sim-ticks 2000 >"$log" 2>&1 \
      || { cat "$log" >&2; exit 1; }
    need 'skirmish setup opponents=1'
    need 'deviation=1'
    need 'skirmish seed=1'
    need 'skirmish gang=2 deleted'
    need 'neutral-ai=1'
    need_re 'end screen (WIN|LOSS)'
    need_re 'result (win|lose)'
    need 'menu result'
    ;;
  seed)
    other=$(mktemp)
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --seed 11 \
      --sim-ticks 80 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --seed 11 \
      --sim-ticks 80 >"$other" 2>&1 || { cat "$other" >&2; exit 1; }
    third=$(mktemp)
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --seed 12 \
      --sim-ticks 80 >"$third" 2>&1 || { cat "$third" >&2; exit 1; }
    h1=$(ai_lines "$log" | sha256sum | awk '{print $1}')
    h2=$(ai_lines "$other" | sha256sum | awk '{print $1}')
    h3=$(ai_lines "$third" | sha256sum | awk '{print $1}')
    if [ -z "$h1" ] || [ "$h1" != "$h2" ]; then
      echo "same seed did not hash the same" >&2
      ai_lines "$log" >&2
      ai_lines "$other" >&2
      exit 1
    fi
    if [ "$h1" = "$h3" ]; then
      echo "different seed made the same decisions" >&2
      ai_lines "$log" >&2
      ai_lines "$third" >&2
      exit 1
    fi
    rm -f "$other" "$third"
    ;;
  menu)
    "$bin" --headless --data "$data" --menu-script "$4" >"$log" 2>&1 \
      || { cat "$log" >&2; exit 1; }
    need 'menu skirmish'
    need 'skirmish opponents='
    need 'skirmish predict=STEADY'
    need 'deviation='
    need 'skirmish seed='
    ;;
  *)
    echo "unknown skirmish kind $kind" >&2
    exit 2
    ;;
esac
echo "$kind ok"
