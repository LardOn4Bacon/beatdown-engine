#!/bin/bash
# Synthetic shortcuts.vdf: backup, keep other games, add Beatdown once.
set -euo pipefail
root=$(CDPATH='' cd -- "$(dirname "$0")/.." && pwd)
helper=$root/packaging/install-steam-shortcut.sh
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

fail() {
  echo "steam_shortcut: $*" >&2
  exit 1
}

bundle=$work/bundle
mkdir -p "$bundle"
cp "$root/launch-beatdown.sh" "$bundle/launch-beatdown.sh"
cp "$root/packaging/install-steam-shortcut.sh" "$bundle/install-steam-shortcut.sh"
cp "$root/packaging/steam_shortcut.py" "$bundle/steam_shortcut.py"
chmod +x "$bundle/launch-beatdown.sh" "$bundle/install-steam-shortcut.sh"

python3 - "$work" <<'PY'
import struct
from pathlib import Path

work = Path(__import__("sys").argv[1])

def cstr(text):
    return text.encode("utf-8") + b"\x00"

def entry(name, exe):
    out = bytearray()
    def i32(key, value):
        out.append(0x02)
        out.extend(cstr(key))
        out.extend(struct.pack("<i", value))
    def s(key, value):
        out.append(0x01)
        out.extend(cstr(key))
        out.extend(cstr(value))
    i32("appid", 12345)
    s("AppName", name)
    s("Exe", exe)
    s("StartDir", '"/opt/other"')
    s("LaunchOptions", "")
    i32("IsHidden", 0)
    out.append(0x00)
    out.extend(cstr("tags"))
    out.append(0x08)
    out.append(0x08)
    return bytes(out)

blob = bytearray()
blob.append(0x00)
blob.extend(cstr("shortcuts"))
blob.append(0x00)
blob.extend(cstr("0"))
blob.extend(entry("Other Game", '"/opt/other/game"'))
blob.append(0x08)
blob.append(0x08)
vdf = work / "userdata" / "config"
vdf.mkdir(parents=True)
(vdf / "shortcuts.vdf").write_bytes(bytes(blob))
PY

vdf=$work/userdata/config/shortcuts.vdf
cp "$vdf" "$work/shortcuts.original"
"$helper" --bundle "$bundle" --vdf "$vdf" >"$work/first.log" 2>&1 || {
  cat "$work/first.log" >&2
  fail "first install failed"
}
[ -f "$vdf.bak" ] || fail "shortcuts.vdf.bak was not written"
python3 - "$vdf.bak" "$work/shortcuts.original" <<'PY' || fail "backup is not the original shortcuts.vdf"
from pathlib import Path
import sys
left, right = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes()
raise SystemExit(0 if left == right else 1)
PY

python3 - "$root" "$vdf" "$bundle" <<'PY'
import importlib.util
import sys
from pathlib import Path

root, vdf, bundle = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
spec = importlib.util.spec_from_file_location("steam_shortcut", root / "packaging/steam_shortcut.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

bak = Path(str(vdf) + ".bak")
if not bak.is_file():
    raise SystemExit("backup missing")
original = mod.load_shortcuts(bak)
if original["shortcuts"]["0"]["AppName"] != "Other Game":
    raise SystemExit("backup lost the existing shortcut")

now = mod.load_shortcuts(vdf)
names = [entry.get("AppName") for entry in now["shortcuts"].values()]
if names.count("Other Game") != 1:
    raise SystemExit(f"existing shortcut was not kept: {names}")
if names.count("Beatdown") != 1:
    raise SystemExit(f"Beatdown was not added once: {names}")
beat = next(entry for entry in now["shortcuts"].values() if entry.get("AppName") == "Beatdown")
exe = beat.get("Exe", "")
if "launch-beatdown.sh" not in exe:
    raise SystemExit(f"Beatdown Exe is wrong: {exe}")
start = beat.get("StartDir", "")
if str(bundle) not in start:
    raise SystemExit(f"Beatdown StartDir is wrong: {start}")
print("first install kept Other Game and added Beatdown")
PY

"$helper" --bundle "$bundle" --vdf "$vdf" >"$work/second.log" 2>&1 || {
  cat "$work/second.log" >&2
  fail "second install failed"
}
grep -q 'already up to date' "$work/second.log" || {
  cat "$work/second.log" >&2
  fail "second install was not idempotent"
}
python3 - "$root" "$vdf" <<'PY'
import importlib.util
import sys
from pathlib import Path

root, vdf = Path(sys.argv[1]), Path(sys.argv[2])
spec = importlib.util.spec_from_file_location("steam_shortcut", root / "packaging/steam_shortcut.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
now = mod.load_shortcuts(vdf)
names = [entry.get("AppName") for entry in now["shortcuts"].values()]
if names.count("Beatdown") != 1 or names.count("Other Game") != 1:
    raise SystemExit(f"second install changed the shortcut set: {names}")
print("second install left one Beatdown shortcut")
PY

# A missing Steam tree is a clear error, not a crash.
set +e
HOME=$work/empty-home "$helper" --bundle "$bundle" --home "$work/empty-home" >"$work/missing.log" 2>&1
missing_rc=$?
set -e
[ "$missing_rc" -ne 0 ] || fail "missing Steam userdata exited 0"
grep -q 'no Steam userdata' "$work/missing.log" || {
  cat "$work/missing.log" >&2
  fail "missing Steam userdata was not named"
}

echo "steam shortcut synthetic vdf: ok"
