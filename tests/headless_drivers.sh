#!/bin/bash
# --headless must force the dummy SDL drivers even when the environment
# already names a real video driver, which is what launch-beatdown.sh
# exports on the Retroid Pocket 6.
set -euo pipefail

launcher=$(readlink -f "$1")
bin=$(readlink -f "$2")
fixtures=$(readlink -f "$3")

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT

ln -s "$launcher" "$root/launch-beatdown.sh"
ln -s "$bin" "$root/beatdown"
mkdir -p "$root/config"

log=$root/log.txt
set +e
# A private HOME keeps the run off the user's beatdown settings. Pointing
# dbus at a disabled bus avoids an autolaunched session that LeakSanitizer
# reports from SDL. The preset drivers are the ones --headless must replace.
env -u BEATDOWN_DATA -u BEATDOWN_MUSIC -u BEATDOWN_MOVIES \
  HOME="$root" \
  XDG_CONFIG_HOME="$root/config" \
  DBUS_SESSION_BUS_ADDRESS=disabled: \
  SDL_VIDEODRIVER=wayland,x11 \
  SDL_AUDIODRIVER=alsa \
  "$root/launch-beatdown.sh" \
    --headless --frames 1 --base 640x480 \
    --data "$fixtures" \
    --map maps/sample.map --units off \
  >"$log" 2>&1
status=$?
set -e

if [ "$status" -ne 0 ]; then
  echo "headless launch exited $status" >&2
  cat "$log" >&2
  exit 1
fi

fail() {
  echo "$1" >&2
  cat "$log" >&2
  exit 1
}

grep -q 'forcing SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy' "$log" \
  || fail "log did not report forcing the dummy drivers"
grep -q 'video driver: dummy' "$log" || fail "video driver was not dummy"
grep -q 'audio driver: dummy' "$log" || fail "audio driver was not dummy"
if grep -E -q 'video driver: (wayland|x11)' "$log"; then
  fail "headless selected a real video driver"
fi

echo "headless dummy drivers ok"
