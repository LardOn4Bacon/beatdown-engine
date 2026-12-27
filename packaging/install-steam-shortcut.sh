#!/bin/sh
# Register Beatdown as a Steam non-Steam shortcut on Armada OS / desktop Linux.
# Existing shortcuts are kept. shortcuts.vdf is backed up before a write.
# Re-running updates the Beatdown entry and does not add a second one.
set -eu

PROG=${0##*/}
ROOT=$(CDPATH='' cd -- "$(dirname "$0")" && pwd)

say() { printf '%s\n' "$*"; }
die() { printf '%s: %s\n' "$PROG" "$*" >&2; exit 1; }

usage() {
  cat <<USAGE
usage: $PROG [options]

  --bundle DIR     engine bundle with launch-beatdown.sh (default: this folder,
                   or the parent folder when this script lives in packaging/)
  --exe PATH       launcher to register (default: BUNDLE/launch-beatdown.sh)
  --vdf PATH       write this shortcuts.vdf instead of searching Steam userdata
  --home DIR       home directory used to find Steam (default: \$HOME)
  --launch-options TEXT
                   Steam launch options stored with the shortcut
  -h, --help       this text
USAGE
}

BUNDLE=
EXE=
VDF=
HOME_DIR=${HOME:-}
LAUNCH_OPTIONS=
while [ $# -gt 0 ]; do
  case $1 in
    -h|--help) usage; exit 0 ;;
    --bundle) [ $# -ge 2 ] || die "--bundle needs a folder"; BUNDLE=$2; shift 2 ;;
    --exe) [ $# -ge 2 ] || die "--exe needs a path"; EXE=$2; shift 2 ;;
    --vdf) [ $# -ge 2 ] || die "--vdf needs a path"; VDF=$2; shift 2 ;;
    --home) [ $# -ge 2 ] || die "--home needs a folder"; HOME_DIR=$2; shift 2 ;;
    --launch-options) [ $# -ge 2 ] || die "--launch-options needs text"; LAUNCH_OPTIONS=$2; shift 2 ;;
    --) shift; break ;;
    -*) usage >&2; die "unknown option: $1" ;;
    *) usage >&2; die "unexpected argument: $1" ;;
  esac
done

if [ -z "$BUNDLE" ]; then
  if [ -f "$ROOT/launch-beatdown.sh" ]; then
    BUNDLE=$ROOT
  elif [ -f "$ROOT/../launch-beatdown.sh" ]; then
    BUNDLE=$(CDPATH='' cd -- "$ROOT/.." && pwd)
  else
    die "launch-beatdown.sh not found. Pass --bundle DIR."
  fi
fi
BUNDLE=$(CDPATH='' cd -- "$BUNDLE" && pwd) || die "bundle folder not found"
if [ -z "$EXE" ]; then
  EXE="$BUNDLE/launch-beatdown.sh"
fi
[ -f "$EXE" ] || die "launcher not found: $EXE"

PY=
if [ -f "$ROOT/steam_shortcut.py" ]; then
  PY="$ROOT/steam_shortcut.py"
elif [ -f "$BUNDLE/steam_shortcut.py" ]; then
  PY="$BUNDLE/steam_shortcut.py"
elif [ -f "$ROOT/../packaging/steam_shortcut.py" ]; then
  PY="$ROOT/../packaging/steam_shortcut.py"
fi
[ -n "$PY" ] || die "steam_shortcut.py not found next to this script"
command -v python3 >/dev/null 2>&1 || die "python3 is required to edit shortcuts.vdf"

set -- python3 "$PY" --exe "$EXE" --start-dir "$BUNDLE" --launch-options "$LAUNCH_OPTIONS"
if [ -n "$VDF" ]; then
  set -- "$@" --vdf "$VDF"
elif [ -n "$HOME_DIR" ]; then
  set -- "$@" --home "$HOME_DIR"
fi
exec "$@"
