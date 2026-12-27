#!/bin/sh
# Gamescope / Steam Game Mode helper.
# Inside an existing Gamescope session (Game Mode), this is launch-beatdown.sh.
# From KDE Desktop Mode, wrap a 1920x1080 Gamescope session when gamescope is
# installed. If gamescope is missing, fall back to launch-beatdown.sh.
set -eu

ROOT=$(CDPATH='' cd -- "$(dirname "$0")" && pwd)
LAUNCH="$ROOT/launch-beatdown.sh"

if [ ! -x "$LAUNCH" ] && [ -f "$LAUNCH" ]; then
  chmod +x "$LAUNCH" 2>/dev/null || true
fi
if [ ! -f "$LAUNCH" ]; then
  echo "launch-beatdown.sh not found next to launch-beatdown-gamescope.sh" >&2
  exit 1
fi

# Already inside Gamescope or a Steam Game Mode session: do not nest.
if [ -n "${GAMESCOPE_WAYLAND_DISPLAY:-}" ] || [ -n "${SteamAppId:-}" ]; then
  exec "$LAUNCH" "$@"
fi

if command -v gamescope >/dev/null 2>&1; then
  exec gamescope -W 1920 -H 1080 -w 1920 -h 1080 -f -- "$LAUNCH" "$@"
fi

exec "$LAUNCH" "$@"
