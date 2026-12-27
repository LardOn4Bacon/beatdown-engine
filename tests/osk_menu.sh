#!/bin/bash
# Controller-only OSK: A on the campaign name row opens it, A/X/B/Y edit the
# name, and no debug screen opens. Back still opens the keyboard.
set -euo pipefail
bin=$1
data=$2
root=$3
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
log=$work/log.txt

fail() {
  echo "$1" >&2
  cat "$log" >&2
  exit 1
}

export HOME=$work/home
export XDG_CONFIG_HOME=$work/config
export XDG_DATA_HOME=$work/data
export BEATDOWN_PROGRESS=$work/campaign.progress
# A disabled bus keeps LeakSanitizer from reporting SDL's dbus autolaunch.
export DBUS_SESSION_BUS_ADDRESS=disabled:
mkdir -p "$HOME" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"

"$bin" --headless --data "$data" --menu-script "$root/menu_osk.txt" >"$log" 2>&1 \
  || fail "osk menu run failed"
grep -q 'menu campaign' "$log" || fail "campaign menu did not open"
grep -q 'osk open' "$log" || fail "A on the campaign name row did not open the OSK"
grep -q 'osk close' "$log" || fail "Y did not close the OSK"
grep -q 'campaign name=B ' "$log" || fail "A/X/B/Y did not leave the typed name"
if grep -q 'screen input-test' "$log"; then
  fail "input test opened during the OSK flow"
fi
if grep -q 'screen viewer' "$log"; then
  fail "viewer opened during the OSK flow"
fi
if grep -q 'debug overlay' "$log"; then
  fail "debug overlay opened during the OSK flow"
fi

"$bin" --headless --data "$data" --menu-script "$root/menu_osk_back.txt" >"$log" 2>&1 \
  || fail "osk back run failed"
grep -q 'osk open' "$log" || fail "Back on the campaign name row did not open the OSK"
grep -q 'osk close' "$log" || fail "Start did not close the OSK"
if grep -q 'screen input-test' "$log" || grep -q 'debug overlay' "$log"; then
  fail "Back opened a debug screen"
fi

echo "osk controller flow ok"
