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
  seek)
    # Gangs start 561 px apart with no routes. Every seed and predictability
    # must reach WIN or LOSS, and the seek step has to be what moved them.
    for seed in 1 2 5 11 42; do
      for predict in steady mixed wild; do
        "$bin" --headless --data "$data" --mission maps/mpfar.map \
          --ai-player --skirmish-opponents 3 --skirmish-predict "$predict" \
          --seed "$seed" --sim-ticks 8000 >"$log" 2>&1 \
          || { echo "run failed seed=$seed predict=$predict" >&2; cat "$log" >&2; exit 1; }
        if ! grep -E -q 'end screen (WIN|LOSS)' "$log" || ! grep -E -q 'result (win|lose)' "$log"; then
          echo "no end seed=$seed predict=$predict" >&2
          grep -E 'result |end screen|decide=seek' "$log" | tail -30 >&2
          exit 1
        fi
        if ! grep -q 'decide=seek' "$log" || ! grep -q 'gangs red=1 yellow=1 blue=1 green=1' "$log"; then
          echo "seek did not run seed=$seed predict=$predict" >&2
          cat "$log" >&2
          exit 1
        fi
        if ! grep -q "skirmish seed=$seed" "$log"; then
          echo "seed was not logged seed=$seed" >&2
          exit 1
        fi
      done
    done
    ;;
  seek-seed)
    state_of() {
      grep -E 'skirmish-ai |result |sim now=|unit ' "$1" || true
    }
    other=$(mktemp)
    third=$(mktemp)
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --seed 11 \
      --sim-ticks 8000 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --seed 11 \
      --sim-ticks 8000 >"$other" 2>&1 || { cat "$other" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --seed 12 \
      --sim-ticks 8000 >"$third" 2>&1 || { cat "$third" >&2; exit 1; }
    h1=$(state_of "$log" | sha256sum | awk '{print $1}')
    h2=$(state_of "$other" | sha256sum | awk '{print $1}')
    h3=$(state_of "$third" | sha256sum | awk '{print $1}')
    if [ -z "$h1" ] || [ "$h1" != "$h2" ]; then
      echo "same seed did not hash the same" >&2
      exit 1
    fi
    if [ "$h1" = "$h3" ]; then
      echo "different seed made the same skirmish" >&2
      exit 1
    fi
    if ! grep -E -q 'result (win|lose)' "$log" || ! grep -q 'decide=seek' "$log"; then
      echo "seek-seed run did not finish" >&2
      exit 1
    fi
    rm -f "$other" "$third"
    ;;
  menu-seed)
    script=$4
    one=$(mktemp)
    two=$(mktemp)
    three=$(mktemp)
    run_menu() {
      "$bin" --headless --data "$data" --menu-script "$script" \
        --seed "$1" --skirmish-opponents 3 --skirmish-predict wild \
        --sim-ticks 400 >"$2" 2>&1 || { cat "$2" >&2; exit 1; }
    }
    run_menu 21 "$one"
    run_menu 21 "$two"
    run_menu 22 "$three"
    for f in "$one" "$two"; do
      if ! grep -q 'skirmish seed=21' "$f" || ! grep -q 'maps/mpfar.map' "$f"; then
        echo "menu seed run missing seed or map" >&2
        cat "$f" >&2
        exit 1
      fi
      if ! grep -q 'requested=3' "$f" || ! grep -q 'predict=WILD' "$f"; then
        echo "menu flags were not applied" >&2
        cat "$f" >&2
        exit 1
      fi
      if ! grep -q 'decide=seek' "$f"; then
        echo "menu skirmish did not seek" >&2
        cat "$f" >&2
        exit 1
      fi
    done
    m1=$(grep 'skirmish-ai ' "$one" | sha256sum | awk '{print $1}')
    m2=$(grep 'skirmish-ai ' "$two" | sha256sum | awk '{print $1}')
    m3=$(grep 'skirmish-ai ' "$three" | sha256sum | awk '{print $1}')
    if [ -z "$m1" ] || [ "$m1" != "$m2" ]; then
      echo "menu-script same seed did not match" >&2
      exit 1
    fi
    if [ "$m1" = "$m3" ]; then
      echo "menu-script different seed matched" >&2
      exit 1
    fi
    if "$bin" --headless --seed 1 --frames 1 >"$log" 2>&1; then
      echo "seed without mission or menu-script should fail" >&2
      exit 1
    fi
    if ! grep -q 'require --mission or --menu-script' "$log"; then
      echo "seed error text missing" >&2
      cat "$log" >&2
      exit 1
    fi
    rm -f "$one" "$two" "$three"
    ;;
  *)
    echo "unknown skirmish kind $kind" >&2
    exit 2
    ;;
esac
echo "$kind ok"
