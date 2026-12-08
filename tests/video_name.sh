#!/bin/bash
# A bare movie name is resolved under the data folder without case.
# The fixture is a truncated SMK2, so open fails after the name is found.
set -eu
bin=$1
root=$(mktemp -d)
mkdir -p "$root/VIDIWELL"
printf 'SMK2not-a-real-movie' > "$root/VIDIWELL/HOT_B.SMK"
log=$(mktemp)
shot="$root/out.png"
set +e
"$bin" --headless --data "$root" --video-test hot_b --frames 1 --screenshot "$shot" >"$log" 2>&1
code=$?
set -e
if grep -q 'was not found' "$log"; then
  echo "bare movie name was not resolved" >&2
  cat "$log" >&2
  exit 1
fi
if ! grep -q 'could not open smacker file' "$log"; then
  echo "resolved movie was not opened" >&2
  cat "$log" >&2
  exit 1
fi
if [ "$code" -eq 0 ]; then
  echo "truncated movie was expected to fail" >&2
  exit 1
fi
if [ -f "$shot" ]; then
  echo "video-test wrote a png for a truncated movie" >&2
  exit 1
fi
set +e
"$bin" --headless --data "$root" --video-test vidiwell/hot_b.smk --frames 1 --screenshot "$shot" >"$log" 2>&1
code=$?
set -e
if grep -q 'was not found' "$log"; then
  echo "mixed-case movie path was not resolved" >&2
  cat "$log" >&2
  exit 1
fi
if ! grep -q 'could not open smacker file' "$log"; then
  echo "mixed-case movie path was not opened" >&2
  cat "$log" >&2
  exit 1
fi
if [ "$code" -eq 0 ]; then
  echo "truncated movie was expected to fail" >&2
  exit 1
fi
rm -rf "$root" "$log"
echo "video-test bare name ok"
