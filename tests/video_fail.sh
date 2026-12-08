#!/bin/bash
# A missing Smacker file must fail. libsmacker ships no encoder, so CI uses
# this load-failure path instead of a synthetic movie.
set -eu
bin=$1
movie=$2
shot=$3
if "$bin" --video-test "$movie" --frames 2 --screenshot "$shot"; then
  echo "video-test was expected to fail" >&2
  exit 1
fi
if [ -f "$shot" ]; then
  echo "video-test wrote a png for a missing file" >&2
  exit 1
fi
echo "video-test load failure ok"
