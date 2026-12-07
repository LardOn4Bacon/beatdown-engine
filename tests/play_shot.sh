#!/bin/bash
# Headless controller script. Reads the camera written next to the fixtures.
set -euo pipefail
bin=$1
data=$2
kind=$3
out=$4
cam=$(tr -d '[:space:]' < "$data/play-camera.txt")
script="$data/select.txt"
if [ "$kind" = path ]; then
  script="$data/path.txt"
fi
"$bin" --headless --base 640x480 --units on \
  --data "$data" --map maps/play.map \
  --camera "$cam" --script "$script" \
  --screenshot "$out"
od -An -t x1 -N 8 "$out" | grep -q '89 50 4e 47'
