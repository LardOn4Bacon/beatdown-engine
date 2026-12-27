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
      --ai-player --skirmish-opponents 1 --skirmish-predict mixed --skirmish-difficulty hard --seed 1 \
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
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --skirmish-difficulty hard --seed 11 \
      --sim-ticks 80 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --skirmish-difficulty hard --seed 11 \
      --sim-ticks 80 >"$other" 2>&1 || { cat "$other" >&2; exit 1; }
    third=$(mktemp)
    "$bin" --headless --data "$data" --mission maps/mpfight.map \
      --ai-player --skirmish-opponents 1 --skirmish-predict wild --skirmish-difficulty hard --seed 12 \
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
          --skirmish-difficulty hard --seed "$seed" --sim-ticks 8000 >"$log" 2>&1 \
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
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --skirmish-difficulty hard --seed 11 \
      --sim-ticks 8000 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --skirmish-difficulty hard --seed 11 \
      --sim-ticks 8000 >"$other" 2>&1 || { cat "$other" >&2; exit 1; }
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --skirmish-difficulty hard --seed 12 \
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
        --seed "$1" --skirmish-opponents 3 --skirmish-predict wild --skirmish-difficulty hard \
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
  difficulty)
    # Human gang stands. Three computer gangs, mixed, seed 21. Length rises as
    # the setting softens, and the local result goes from a loss to a win.
    # Hard matches the hashes from before this setting existed.
    state_of() {
      grep -E 'skirmish-ai |result |sim now=|unit ' "$1" || true
    }
    run_diff() {
      local diff=$1 seed=$2 out=$3 ticks=$4
      "$bin" --headless --data "$data" --mission maps/mpfar.map \
        --skirmish-opponents 3 --skirmish-predict mixed --skirmish-difficulty "$diff" \
        --seed "$seed" --sim-ticks "$ticks" >"$out" 2>&1 || { cat "$out" >&2; exit 1; }
    }
    hard=$(mktemp)
    normal=$(mktemp)
    easy=$(mktemp)
    hard2=$(mktemp)
    normal2=$(mktemp)
    easy2=$(mktemp)
    run_diff hard 21 "$hard" 4000
    run_diff hard 21 "$hard2" 4000
    run_diff normal 21 "$normal" 4000
    run_diff normal 21 "$normal2" 4000
    run_diff easy 21 "$easy" 6000
    run_diff easy 21 "$easy2" 6000
    tick_of() { grep -E 'result ' "$1" | head -1 | sed -n 's/.*tick=\([0-9]*\).*/\1/p'; }
    end_of() { grep -E 'result ' "$1" | head -1; }
    ht=$(tick_of "$hard")
    nt=$(tick_of "$normal")
    et=$(tick_of "$easy")
    echo "difficulty seed=21 mixed opponents=3 hard=$(end_of "$hard") normal=$(end_of "$normal") easy=$(end_of "$easy")"
    if [ -z "$ht" ] || [ -z "$nt" ] || [ -z "$et" ]; then
      echo "a difficulty run did not end" >&2
      exit 1
    fi
    if [ "$ht" -ge "$nt" ] || [ "$nt" -ge "$et" ]; then
      echo "match length did not rise as difficulty dropped ($ht $nt $et)" >&2
      exit 1
    fi
    if ! grep -q 'result lose' "$hard" || ! grep -q 'result win' "$easy"; then
      echo "outcome did not rise from hard loss to easy win" >&2
      end_of "$hard" >&2
      end_of "$normal" >&2
      end_of "$easy" >&2
      exit 1
    fi
    hh=$(state_of "$hard" | sha256sum | awk '{print $1}')
    hh2=$(state_of "$hard2" | sha256sum | awk '{print $1}')
    nh=$(state_of "$normal" | sha256sum | awk '{print $1}')
    nh2=$(state_of "$normal2" | sha256sum | awk '{print $1}')
    eh=$(state_of "$easy" | sha256sum | awk '{print $1}')
    eh2=$(state_of "$easy2" | sha256sum | awk '{print $1}')
    if [ -z "$hh" ] || [ "$hh" != "$hh2" ] || [ "$nh" != "$nh2" ] || [ "$eh" != "$eh2" ]; then
      echo "same seed did not hash the same within a difficulty" >&2
      echo "hard $hh $hh2" >&2
      echo "normal $nh $nh2" >&2
      echo "easy $eh $eh2" >&2
      exit 1
    fi
    if [ "$hh" = "$nh" ] || [ "$nh" = "$eh" ]; then
      echo "different difficulties produced the same hash" >&2
      exit 1
    fi
    # Pre-change hashes. --ai-player, opponents 3, sim-ticks 8000, seed 11.
    pin_mixed=3592e01aa26ab79b3d80e374d876a8a415d65fdd2e47e8476a01725712c75519
    pin_wild=614bd219fdc6d3ce0dd5f27b2d6eb411fa5b1eda7fa20f526b8c0d8cb9d3d7d8
    pinned=$(mktemp)
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict mixed --skirmish-difficulty hard \
      --seed 11 --sim-ticks 8000 >"$pinned" 2>&1 || { cat "$pinned" >&2; exit 1; }
    got=$(state_of "$pinned" | sha256sum | awk '{print $1}')
    if [ "$got" != "$pin_mixed" ]; then
      echo "hard mixed seed 11 hash changed" >&2
      echo "got $got" >&2
      echo "pin $pin_mixed" >&2
      exit 1
    fi
    "$bin" --headless --data "$data" --mission maps/mpfar.map \
      --ai-player --skirmish-opponents 3 --skirmish-predict wild --skirmish-difficulty hard \
      --seed 11 --sim-ticks 8000 >"$pinned" 2>&1 || { cat "$pinned" >&2; exit 1; }
    got=$(state_of "$pinned" | sha256sum | awk '{print $1}')
    if [ "$got" != "$pin_wild" ]; then
      echo "hard wild seed 11 hash changed" >&2
      echo "got $got" >&2
      echo "pin $pin_wild" >&2
      exit 1
    fi
    # CLI override through a menu script. The row is not touched; the flag wins.
    if [ -n "${4:-}" ]; then
      "$bin" --headless --data "$data" --menu-script "$4" \
        --seed 21 --skirmish-opponents 3 --skirmish-predict mixed --skirmish-difficulty easy \
        --sim-ticks 200 >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
      if ! grep -q 'difficulty=EASY' "$log"; then
        echo "menu-script did not take --skirmish-difficulty" >&2
        cat "$log" >&2
        exit 1
      fi
    fi
    if [ -n "${5:-}" ]; then
      cfg=$(mktemp -d)
      BEATDOWN_CONFIG_DIR="$cfg" "$bin" --headless --data "$data" --menu-script "$5" >"$log" 2>&1 \
        || { cat "$log" >&2; exit 1; }
      if ! grep -q 'skirmish difficulty=EASY' "$log"; then
        echo "difficulty row did not step to easy" >&2
        cat "$log" >&2
        exit 1
      fi
      if ! grep -q 'skirmish_difficulty=easy' "$cfg/settings.cfg"; then
        echo "difficulty was not saved" >&2
        cat "$cfg/settings.cfg" >&2 || true
        exit 1
      fi
      rm -rf "$cfg"
    fi
    rm -f "$hard" "$normal" "$easy" "$hard2" "$normal2" "$easy2" "$pinned"
    ;;
  finish)
    # Idle player, four members a gang. Easy and normal used to stall on
    # outnumbered regroup. Every seed here has to reach WIN or LOSS.
    for diff in hard normal easy; do
      for seed in 1 2 4 6; do
        "$bin" --headless --data "$data" --mission maps/mppack.map \
          --skirmish-opponents 3 --skirmish-predict mixed --skirmish-difficulty "$diff" \
          --seed "$seed" --sim-ticks 12000 >"$log" 2>&1 \
          || { echo "finish run failed diff=$diff seed=$seed" >&2; cat "$log" >&2; exit 1; }
        if ! grep -E -q 'result (win|lose)' "$log"; then
          echo "finish stalled diff=$diff seed=$seed" >&2
          grep -E 'result |gangs |decide=seek-retreat|decide=seek-finish' "$log" | tail -20 >&2
          exit 1
        fi
      done
    done
    ;;
  *)
    echo "unknown skirmish kind $kind" >&2
    exit 2
    ;;
esac
echo "$kind ok"
