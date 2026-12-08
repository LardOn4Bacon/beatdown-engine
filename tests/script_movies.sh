#!/bin/bash
# The same headless script must log the same sim with and without movies.
set -euo pipefail
bin=$1
fixtures=$2
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
cp -a "$fixtures/." "$root/plain/"
cp -a "$fixtures/." "$root/with/"
mkdir -p "$root/with/VIDIWELL"
printf 'SMK2not-a-real-movie' > "$root/with/VIDIWELL/HOT_B.SMK"
printf 'SMK2not-a-real-movie' > "$root/with/VIDIWELL/SOAR.SMK"
printf 'SMK2not-a-real-movie' > "$root/with/VIDIWELL/STANSUNG.SMK"
printf '0 select 0\n48 move 0,0\n' > "$root/run.txt"

ticks() {
  grep -E '\[beatdown\] (sim now=|unit )' "$1" || true
}

run() {
  "$bin" --headless --units off --data "$1" --map maps/sample.map \
    --script "$root/run.txt" --debug-log 1 >"$2" 2>&1
}

run "$root/plain" "$root/plain.log"
run "$root/with" "$root/with.log"
if grep -q '\[beatdown\] video:' "$root/with.log"; then
  echo "headless --script opened a startup movie" >&2
  cat "$root/with.log" >&2
  exit 1
fi
ticks "$root/plain.log" > "$root/plain.ticks"
ticks "$root/with.log" > "$root/with.ticks"
if ! cmp -s "$root/plain.ticks" "$root/with.ticks"; then
  echo "tick log changed when VIDIWELL was present" >&2
  diff -u "$root/plain.ticks" "$root/with.ticks" >&2 || true
  exit 1
fi
if [ ! -s "$root/plain.ticks" ]; then
  echo "script produced no sim log" >&2
  exit 1
fi
echo "script movie determinism ok"
