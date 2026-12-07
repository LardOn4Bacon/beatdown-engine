#!/bin/sh
# Launch the Beatdown engine from this directory.
# Gamescope / Steam Game Mode and KDE can both run this script.
# SDL tries Wayland, then X11, unless SDL_VIDEODRIVER is already set.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
cd "$ROOT"

if [ -z "${SDL_VIDEODRIVER:-}" ]; then
  export SDL_VIDEODRIVER=wayland,x11
fi

if [ -f "$ROOT/libSDL2-2.0.so.0" ]; then
  export LD_LIBRARY_PATH="$ROOT${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

if [ -n "${BEATDOWN_DATA:-}" ]; then
  set -- --data "$BEATDOWN_DATA" "$@"
elif [ -f "$ROOT/beatdown.conf" ]; then
  data=$(sed -n 's/^[[:space:]]*data[[:space:]]*=[[:space:]]*//p' "$ROOT/beatdown.conf" | head -n 1)
  data=$(printf '%s' "$data" | tr -d '\r')
  data=${data#"${data%%[![:space:]]*}"}
  data=${data%"${data##*[![:space:]]}"}
  case "$data" in
    \"*\") data=${data#\"}; data=${data%\"} ;;
    \'*\') data=${data#\'}; data=${data%\'} ;;
  esac
  if [ -n "$data" ]; then
    set -- --data "$data" "$@"
  fi
fi

if [ -x "$ROOT/beatdown" ]; then
  exec "$ROOT/beatdown" "$@"
fi
if [ -x "$ROOT/build/beatdown" ]; then
  exec "$ROOT/build/beatdown" "$@"
fi

echo "beatdown binary not found next to launch-beatdown.sh or in build/" >&2
exit 1
