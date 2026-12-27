#!/bin/bash
# Launcher video-driver selection for KDE Desktop Mode and Gamescope Game Mode.
# Also proves GAMESCOPE_WAYLAND_DISPLAY and SteamAppId do not crash a headless run.
set -euo pipefail
launcher=$(readlink -f "$1")
gamescope_helper=$(readlink -f "$2")
bin=$(readlink -f "$3")
fixtures=$(readlink -f "$4")

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT

fail() {
  echo "launch_gamescope: $*" >&2
  if [ -f "$root/log.txt" ]; then
    cat "$root/log.txt" >&2
  fi
  exit 1
}

ln -s "$launcher" "$root/launch-beatdown.sh"
ln -s "$gamescope_helper" "$root/launch-beatdown-gamescope.sh"
ln -s "$bin" "$root/beatdown"

print_env() {
  env -u SDL_VIDEODRIVER -u WAYLAND_DISPLAY -u GAMESCOPE_WAYLAND_DISPLAY -u SteamAppId \
    BEATDOWN_LAUNCH_PRINT_ENV=1 "$@" "$root/launch-beatdown.sh"
}

has_line() {
  local text=$1
  local want=$2
  printf '%s\n' "$text" >"$root/env.txt"
  grep -q -x -F "$want" "$root/env.txt"
}

out=$(print_env)
has_line "$out" 'SDL_VIDEODRIVER=wayland,x11' || fail "KDE launch did not ask for wayland,x11: $out"

out=$(print_env GAMESCOPE_WAYLAND_DISPLAY=gamescope-0)
has_line "$out" 'SDL_VIDEODRIVER=wayland' || fail "Gamescope launch did not ask for wayland: $out"
has_line "$out" 'WAYLAND_DISPLAY=gamescope-0' || fail "Gamescope socket was not copied to WAYLAND_DISPLAY: $out"

out=$(print_env GAMESCOPE_WAYLAND_DISPLAY=gamescope-0 WAYLAND_DISPLAY=wayland-1 SteamAppId=42)
has_line "$out" 'SDL_VIDEODRIVER=wayland' || fail "Steam Game Mode did not keep wayland: $out"
has_line "$out" 'WAYLAND_DISPLAY=wayland-1' || fail "existing WAYLAND_DISPLAY was overwritten: $out"
has_line "$out" 'SteamAppId=42' || fail "SteamAppId was dropped: $out"

out=$(env -u SDL_VIDEODRIVER BEATDOWN_LAUNCH_PRINT_ENV=1 "$root/launch-beatdown.sh" --headless)
has_line "$out" 'SDL_VIDEODRIVER=' || fail "--headless pinned a video driver: $out"

out=$(env -u SDL_VIDEODRIVER -u GAMESCOPE_WAYLAND_DISPLAY SteamAppId=99 \
  BEATDOWN_LAUNCH_PRINT_ENV=1 "$root/launch-beatdown-gamescope.sh")
has_line "$out" 'SDL_VIDEODRIVER=wayland,x11' || fail "SteamAppId helper nested or changed the desktop driver: $out"

out=$(env -u SDL_VIDEODRIVER GAMESCOPE_WAYLAND_DISPLAY=gamescope-0 \
  BEATDOWN_LAUNCH_PRINT_ENV=1 "$root/launch-beatdown-gamescope.sh")
has_line "$out" 'SDL_VIDEODRIVER=wayland' || fail "in-session gamescope helper did not use wayland: $out"

log=$root/log.txt
env -u BEATDOWN_DATA HOME="$root" XDG_CONFIG_HOME="$root/config" \
  DBUS_SESSION_BUS_ADDRESS=disabled: \
  GAMESCOPE_WAYLAND_DISPLAY=gamescope-0 \
  SteamAppId=4242 \
  "$root/launch-beatdown.sh" \
    --headless --frames 1 --base 640x480 \
    --data "$fixtures" \
    --map maps/sample.map --units off \
  >"$log" 2>&1 || fail "headless launch with Gamescope/Steam env crashed"
grep -q 'video driver: dummy' "$log" || fail "headless run did not stay on the dummy driver"

echo "gamescope launcher env ok"
