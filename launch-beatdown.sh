#!/bin/sh
# Launch the Beatdown engine from this directory.
# Gamescope / Steam Game Mode and KDE Desktop Mode both run this script.
# --headless does not set a video driver; the engine forces dummy.
#
# Video driver, unless SDL_VIDEODRIVER is already set:
#   Gamescope (GAMESCOPE_WAYLAND_DISPLAY): Wayland
#   otherwise: Wayland, then X11
# If Gamescope named a socket and WAYLAND_DISPLAY is empty, that socket is used.
# SteamAppId is left alone. The engine does not require it.
set -eu

ROOT=$(CDPATH='' cd -- "$(dirname "$0")" && pwd)
cd "$ROOT"

if [ -f "$ROOT/libSDL2-2.0.so.0" ]; then
  export LD_LIBRARY_PATH="$ROOT${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

conf_value() {
  file=$1
  key=$2
  [ -f "$file" ] || return 0
  value=$(sed -n "s/^[[:space:]]*${key}[[:space:]]*=[[:space:]]*//p" "$file" | head -n 1)
  value=$(printf '%s' "$value" | tr -d '\r')
  value=${value#"${value%%[![:space:]]*}"}
  value=${value%"${value##*[![:space:]]}"}
  case "$value" in
    \"*\") value=${value#\"}; value=${value%\"} ;;
    \'*\') value=${value#\'}; value=${value%\'} ;;
  esac
  printf '%s' "$value"
}

has_flag() {
  flag=$1
  shift
  for arg in "$@"; do
    if [ "$arg" = "$flag" ]; then
      return 0
    fi
  done
  return 1
}

in_gamescope() {
  [ -n "${GAMESCOPE_WAYLAND_DISPLAY:-}" ]
}

# --headless must not pin Wayland or X11. The engine overwrites both drivers.
if ! has_flag --headless "$@"; then
  if in_gamescope && [ -z "${WAYLAND_DISPLAY:-}" ]; then
    WAYLAND_DISPLAY=$GAMESCOPE_WAYLAND_DISPLAY
    export WAYLAND_DISPLAY
  fi
  if [ -z "${SDL_VIDEODRIVER:-}" ]; then
    if in_gamescope; then
      export SDL_VIDEODRIVER=wayland
    else
      export SDL_VIDEODRIVER=wayland,x11
    fi
  fi
fi

if [ "${BEATDOWN_LAUNCH_PRINT_ENV:-}" = "1" ]; then
  printf 'SDL_VIDEODRIVER=%s\n' "${SDL_VIDEODRIVER-}"
  printf 'WAYLAND_DISPLAY=%s\n' "${WAYLAND_DISPLAY-}"
  printf 'GAMESCOPE_WAYLAND_DISPLAY=%s\n' "${GAMESCOPE_WAYLAND_DISPLAY-}"
  printf 'SteamAppId=%s\n' "${SteamAppId-}"
  exit 0
fi

SETTINGS="${XDG_CONFIG_HOME:-${HOME:-}/.config}/beatdown/settings.cfg"

if ! has_flag --data "$@"; then
  if [ -n "${BEATDOWN_DATA:-}" ]; then
    set -- --data "$BEATDOWN_DATA" "$@"
  else
    data=$(conf_value "$ROOT/beatdown.conf" data)
    if [ -z "$data" ]; then
      data=$(conf_value "$SETTINGS" data)
    fi
    if [ -n "$data" ]; then
      set -- --data "$data" "$@"
    fi
  fi
fi

if ! has_flag --movies "$@"; then
  movies=${BEATDOWN_MOVIES:-}
  if [ -z "$movies" ]; then
    movies=$(conf_value "$ROOT/beatdown.conf" movies)
  fi
  if [ -z "$movies" ]; then
    movies=$(conf_value "$SETTINGS" movies)
  fi
  if [ -n "$movies" ]; then
    set -- --movies "$movies" "$@"
  fi
fi

if ! has_flag --music "$@"; then
  music=${BEATDOWN_MUSIC:-}
  if [ -z "$music" ]; then
    music=$(conf_value "$ROOT/beatdown.conf" music)
  fi
  if [ -z "$music" ]; then
    music=$(conf_value "$SETTINGS" music)
  fi
  if [ -n "$music" ]; then
    set -- --music "$music" "$@"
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
