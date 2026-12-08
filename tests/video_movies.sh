#!/bin/bash
# Movies resolve from --movies and from a symlinked VIDIWELL under the data folder.
set -euo pipefail
bin=$1
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/disc" "$root/data"
printf 'SMK2not-a-real-movie' > "$root/disc/HOT_B.SMK"
ln -s "$root/disc" "$root/data/vidiwell"
shot=$root/out.png
log=$root/log.txt

try() {
  set +e
  "$bin" --headless --data "$root/data" "$@" --video-test hot_b --frames 1 --screenshot "$shot" >"$log" 2>&1
  code=$?
  set -e
  if grep -q 'was not found' "$log"; then
    echo "movie was not resolved: $*" >&2
    cat "$log" >&2
    exit 1
  fi
  if ! grep -q 'could not open smacker file' "$log"; then
    echo "resolved movie was not opened: $*" >&2
    cat "$log" >&2
    exit 1
  fi
  if [ "$code" -eq 0 ]; then
    echo "truncated movie was expected to fail" >&2
    exit 1
  fi
}

try
rm -f "$root/data/vidiwell"
try --movies "$root/disc"
echo "video movie paths ok"
