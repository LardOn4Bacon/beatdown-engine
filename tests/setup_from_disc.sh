#!/bin/bash
# Synthetic end-to-end run of packaging/setup-from-disc.sh.
# Every fixture is generated here. No game files are read or written.
set -euo pipefail

root=$(CDPATH='' cd -- "$(dirname "$0")/.." && pwd)
script=$root/packaging/setup-from-disc.sh
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

need() {
  command -v "$1" >/dev/null 2>&1 || {
    echo "setup_from_disc: missing tool: $1" >&2
    exit 1
  }
}
need python3
need genisoimage
need bchunk
need unshield
need 7z
need isoinfo
need flac
need desktop-file-validate
dash_bin=$(command -v dash)

python3 - "$work" <<'PY'
import struct, subprocess, sys
from pathlib import Path

work = Path(sys.argv[1])

def bcd(n):
    return ((n // 10) << 4) | (n % 10)

def msf_header(lba):
    frames = lba + 150
    m = frames // (75 * 60)
    s = (frames // 75) % 60
    f = frames % 75
    return bytes([bcd(m), bcd(s), bcd(f), 0x01])

SYNC = b"\x00" + b"\xff" * 10 + b"\x00"

def wrap_iso(iso_bytes):
    if len(iso_bytes) % 2048:
        iso_bytes += b"\x00" * (2048 - len(iso_bytes) % 2048)
    out = bytearray()
    n = len(iso_bytes) // 2048
    for i in range(n):
        data = iso_bytes[i * 2048:(i + 1) * 2048]
        out += SYNC + msf_header(i) + data + b"\x00" * 288
    return bytes(out), n

def audio_pcm(sectors, seed):
    raw = bytearray()
    for s in range(sectors * 588):
        sample = (s * (seed + 1) * 17) & 0x7FFF
        raw += struct.pack("<HH", sample, (sample * 3) & 0x7FFF)
    if len(raw) != sectors * 2352:
        raise SystemExit("audio sector size mismatch")
    return bytes(raw)

def msf(sectors):
    m = sectors // (75 * 60)
    s = (sectors // 75) % 60
    f = sectors % 75
    return f"{m:02d}:{s:02d}:{f:02d}"

def build(name, with_cab, smk, pcm2, pcm3):
    stage = work / f"stage-{name}"
    (stage / "VIDIWELL").mkdir(parents=True)
    (stage / "VIDIWELL" / "X.SMK").write_bytes(smk)
    if with_cab:
        # Placeholder bytes, not an InstallShield cabinet. --skip-data needs
        # the name present so the ISO reader can be chosen.
        (stage / "DATA1.CAB").write_bytes(b"placeholder-not-an-installshield-cabinet\n")
        (stage / "DATA1.HDR").write_bytes(b"placeholder-header\n")
    iso_path = work / f"{name}.iso"
    subprocess.check_call(
        ["genisoimage", "-quiet", "-iso-level", "1", "-o", str(iso_path), str(stage)]
    )
    data, nsec = wrap_iso(iso_path.read_bytes())
    dest = work / name
    dest.mkdir()
    (dest / "BEATDOWN.bin").write_bytes(data + pcm2 + pcm3)
    cue = (
        'FILE "BEATDOWN.bin" BINARY\n'
        "  TRACK 01 MODE1/2352\n"
        "    INDEX 01 00:00:00\n"
        "  TRACK 02 AUDIO\n"
        f"    INDEX 01 {msf(nsec)}\n"
        "  TRACK 03 AUDIO\n"
        f"    INDEX 01 {msf(nsec + 75)}\n"
    )
    (dest / "BEATDOWN.cue").write_text(cue)
    return dest

smk = b"SMK2" + b"synthetic-fixture-not-a-movie\n" + bytes(range(64))
pcm2 = audio_pcm(75, 2)
pcm3 = audio_pcm(75, 3)
expect = work / "expect"
expect.mkdir()
(expect / "X.SMK").write_bytes(smk)
(expect / "track02.pcm").write_bytes(pcm2)
(expect / "track03.pcm").write_bytes(pcm3)
build("nocab", False, smk, pcm2, pcm3)
build("cab", True, smk, pcm2, pcm3)
PY

fail() {
  echo "setup_from_disc: $*" >&2
  exit 1
}

run_log() {
  local log=$1
  shift
  if ! "$@" >"$log" 2>&1; then
    echo "command failed: $*" >&2
    cat "$log" >&2
    exit 1
  fi
}

bundle=$work/bundle
mkdir -p "$bundle"
cp "$root/launch-beatdown.sh" "$bundle/launch-beatdown.sh"
cp "$root/beatdown.conf.example" "$bundle/beatdown.conf"
printf '# keep-this-line\n' >>"$bundle/beatdown.conf"
chmod +x "$bundle/launch-beatdown.sh"

export HOME=$work/home
unset XDG_DATA_HOME
mkdir -p "$HOME"

# --- missing DATA1.CAB fails and names the cabinet ---
nocab_log=$work/nocab.log
set +e
"$dash_bin" "$script" --bundle "$bundle" --no-desktop --wav \
  "$work/nocab/BEATDOWN.cue" "$work/install-nocab" >"$nocab_log" 2>&1
nocab_rc=$?
set -e
[ "$nocab_rc" -ne 0 ] || fail "missing DATA1.CAB exited 0"
grep -q 'DATA1.CAB' "$nocab_log" || { cat "$nocab_log" >&2; fail "missing DATA1.CAB was not named"; }
grep -q 'install disc' "$nocab_log" || { cat "$nocab_log" >&2; fail "missing DATA1.CAB was not a clear disc error"; }
if grep -q 'dnf install 7zip' "$nocab_log"; then
  cat "$nocab_log" >&2
  fail "a readable track with no DATA1.CAB was blamed on the ISO reader"
fi
[ ! -d "$work/install-nocab/movies" ] || fail "movies were installed without DATA1.CAB"
[ ! -d "$work/install-nocab/music" ] || fail "music was installed without DATA1.CAB"
if grep -q '^data=' "$bundle/beatdown.conf"; then
  fail "beatdown.conf was rewritten when DATA1.CAB was missing"
fi

# --- movies, music and conf, with a placeholder cabinet and --skip-data ---
install=$work/install-flac
before=$(cksum "$work/cab/BEATDOWN.bin" "$work/cab/BEATDOWN.cue")
run_log "$work/flac.log" "$dash_bin" "$script" --bundle "$bundle" --skip-data \
  "$work/cab/BEATDOWN.cue" "$install"
after=$(cksum "$work/cab/BEATDOWN.bin" "$work/cab/BEATDOWN.cue")
[ "$before" = "$after" ] || fail "the disc image was modified"
cmp -s "$install/movies/X.SMK" "$work/expect/X.SMK" || fail "movie bytes differ"
[ -s "$install/music/track02.flac" ] || fail "track02.flac missing"
[ -s "$install/music/track03.flac" ] || fail "track03.flac missing"
[ ! -e "$install/music/track02.wav" ] || fail "flac run also left a wav"
[ ! -e "$install/data/BEATDOWN.DAT" ] || fail "--skip-data unpacked a cabinet"
grep -q 'skipped (--skip-data)' "$work/flac.log" || fail "skip-data was not reported"
grep -E -q '^iso: (7zz|7z)$' "$work/flac.log" || {
  cat "$work/flac.log" >&2
  fail "a working 7z was not preferred over isoinfo"
}
grep -q -F -x "data=$install/data" "$bundle/beatdown.conf" || fail "data= was not written"
grep -q -F -x "music=$install/music" "$bundle/beatdown.conf" || fail "music= was not written"
grep -q -F -x "movies=$install/movies" "$bundle/beatdown.conf" || fail "movies= was not written"
grep -q 'keep-this-line' "$bundle/beatdown.conf" || fail "existing beatdown.conf lines were dropped"
grep -q 'legally own' "$bundle/beatdown.conf" || fail "conf example comments were dropped"

python3 - "$install" "$work/expect" <<'PY'
import subprocess, sys, wave
from pathlib import Path

install, expect = Path(sys.argv[1]), Path(sys.argv[2])

def pcm(path):
    with wave.open(str(path), "rb") as w:
        if w.getnchannels() != 2 or w.getsampwidth() != 2 or w.getframerate() != 44100:
            raise SystemExit(f"unexpected wav format in {path}")
        return w.readframes(w.getnframes())

for n in ("02", "03"):
    wav = install / f"track{n}.wav"
    subprocess.check_call(
        ["flac", "-s", "-d", "-o", str(wav), str(install / "music" / f"track{n}.flac")]
    )
    got = pcm(wav)
    want = (expect / f"track{n}.pcm").read_bytes()
    if got != want:
        raise SystemExit(f"track{n} pcm mismatch ({len(got)} vs {len(want)})")
    wav.unlink()
PY

desk=$HOME/.local/share/applications/beatdown.desktop
[ -f "$desk" ] || fail "desktop entry was not installed"
desktop-file-validate "$desk"
grep -q -F -x "Exec=\"$bundle/launch-beatdown.sh\"" "$desk" || fail "desktop Exec mismatch"
grep -q -F -x "Path=$bundle" "$desk" || fail "desktop Path mismatch"

# second run skips finished steps and leaves the conf alone
run_log "$work/rerun.log" "$dash_bin" "$script" --bundle "$bundle" --skip-data \
  "$work/cab/BEATDOWN.cue" "$install"
grep -q 'movies: already installed, skipped' "$work/rerun.log" || fail "movies were not skipped"
grep -q 'music: already installed, skipped' "$work/rerun.log" || fail "music was not skipped"
grep -q 'already up to date' "$work/rerun.log" || fail "conf was rewritten on the second run"

# same image addressed by the .bin, wav output, isoinfo instead of 7-Zip
bindir=$work/bin-isoinfo
mkdir -p "$bindir"
for tool in bchunk unshield isoinfo python3 cp mv mkdir rm chmod df awk sed grep tr head tail find cksum cut wc cmp date cat dirname; do
  ln -s "$(command -v "$tool")" "$bindir/$tool"
done
bundle2=$work/bundle-wav
mkdir -p "$bundle2"
cp "$root/launch-beatdown.sh" "$bundle2/launch-beatdown.sh"
chmod +x "$bundle2/launch-beatdown.sh"
install2=$work/install-wav
run_log "$work/wav.log" env PATH="$bindir" HOME="$work/home-wav" "$dash_bin" "$script" \
  --bundle "$bundle2" --skip-data --wav --no-desktop \
  "$work/cab/BEATDOWN.bin" "$install2"
cmp -s "$install2/movies/X.SMK" "$work/expect/X.SMK" || fail "isoinfo movie bytes differ"
[ -s "$install2/music/track02.wav" ] || fail "track02.wav missing"
[ -s "$install2/music/track03.wav" ] || fail "track03.wav missing"
[ ! -e "$install2/music/track02.flac" ] || fail "--wav wrote flac"
grep -q -F -x "music=$install2/music" "$bundle2/beatdown.conf" || fail "wav run did not write music="
python3 - "$install2" "$work/expect" <<'PY'
import sys, wave
from pathlib import Path

install, expect = Path(sys.argv[1]), Path(sys.argv[2])

def pcm(path):
    with wave.open(str(path), "rb") as w:
        return w.readframes(w.getnframes())

for n in ("02", "03"):
    got = pcm(install / "music" / f"track{n}.wav")
    want = (expect / f"track{n}.pcm").read_bytes()
    if got != want:
        raise SystemExit(f"wav track{n} pcm mismatch")
PY

# a movies directory this script did not create is refused
foreign=$work/foreign
mkdir -p "$foreign/movies"
foreign_log=$work/foreign.log
set +e
"$dash_bin" "$script" --bundle "$bundle2" --skip-data --no-desktop --wav \
  "$work/cab/BEATDOWN.cue" "$foreign" >"$foreign_log" 2>&1
foreign_rc=$?
set -e
[ "$foreign_rc" -ne 0 ] || fail "a foreign movies directory was accepted"
grep -q 'was not made by this script' "$foreign_log" || {
  cat "$foreign_log" >&2
  fail "foreign directory error was not clear"
}

# --- no bchunk: the script splits INDEX 01 sectors itself ---
nobin=$work/bin-nobchunk
mkdir -p "$nobin"
for tool in python3 unshield isoinfo flac cp mv mkdir rm chmod df awk sed grep tr head tail find cksum cut wc cmp date cat dirname; do
  ln -s "$(command -v "$tool")" "$nobin/$tool"
done
bundle3=$work/bundle-nobchunk
mkdir -p "$bundle3"
cp "$root/launch-beatdown.sh" "$bundle3/launch-beatdown.sh"
chmod +x "$bundle3/launch-beatdown.sh"
install3=$work/install-nobchunk
run_log "$work/nobchunk.log" env PATH="$nobin" HOME="$work/home-nobchunk" "$dash_bin" "$script" \
  --bundle "$bundle3" --skip-data --wav --no-desktop \
  "$work/cab/BEATDOWN.cue" "$install3"
cmp -s "$install3/movies/X.SMK" "$work/expect/X.SMK" || fail "no-bchunk movie bytes differ"
[ -s "$install3/music/track02.wav" ] || fail "no-bchunk track02.wav missing"
[ -s "$install3/music/track03.wav" ] || fail "no-bchunk track03.wav missing"
grep -q 'splitting with bchunk' "$work/nobchunk.log" && fail "no-bchunk run called bchunk"
python3 - "$install3" "$work/expect" <<'PY'
import sys, wave
from pathlib import Path

install, expect = Path(sys.argv[1]), Path(sys.argv[2])

def pcm(path):
    with wave.open(str(path), "rb") as w:
        if w.getnchannels() != 2 or w.getsampwidth() != 2 or w.getframerate() != 44100:
            raise SystemExit(f"unexpected wav format in {path}")
        return w.readframes(w.getnframes())

for n in ("02", "03"):
    got = pcm(install / "music" / f"track{n}.wav")
    want = (expect / f"track{n}.pcm").read_bytes()
    if got != want:
        raise SystemExit(f"no-bchunk track{n} pcm mismatch ({len(got)} vs {len(want)})")
PY
run_log "$work/nobchunk-rerun.log" env PATH="$nobin" HOME="$work/home-nobchunk" "$dash_bin" "$script" \
  --bundle "$bundle3" --skip-data --wav --no-desktop \
  "$work/cab/BEATDOWN.cue" "$install3"
grep -q 'music: already installed, skipped' "$work/nobchunk-rerun.log" || fail "no-bchunk rerun did not skip music"

# --- 7z and 7za fail: isoinfo is used (Fedora 42 p7zip cannot read this disc) ---
broken=$work/bin-broken7z
mkdir -p "$broken"
for tool in python3 unshield isoinfo flac cp mv mkdir rm chmod df awk sed grep tr head tail find cksum cut wc cmp date cat dirname; do
  ln -s "$(command -v "$tool")" "$broken/$tool"
done
cat >"$broken/7z" <<'EOF'
#!/bin/sh
echo "7-Zip cannot open this image" >&2
exit 2
EOF
cat >"$broken/7za" <<'EOF'
#!/bin/sh
echo "7za 16.02 cannot open this image" >&2
exit 2
EOF
chmod +x "$broken/7z" "$broken/7za"
bundle4=$work/bundle-isoinfo
mkdir -p "$bundle4"
cp "$root/launch-beatdown.sh" "$bundle4/launch-beatdown.sh"
chmod +x "$bundle4/launch-beatdown.sh"
install4=$work/install-isoinfo
run_log "$work/isoinfo.log" env PATH="$broken" HOME="$work/home-isoinfo" "$dash_bin" "$script" \
  --bundle "$bundle4" --skip-data --wav --no-desktop \
  "$work/cab/BEATDOWN.cue" "$install4"
grep -q '^iso: isoinfo$' "$work/isoinfo.log" || {
  cat "$work/isoinfo.log" >&2
  fail "isoinfo was not chosen after 7z and 7za failed"
}
cmp -s "$install4/movies/X.SMK" "$work/expect/X.SMK" || fail "isoinfo fallback movie bytes differ"
python3 - "$install4" "$work/expect" <<'PY'
import sys, wave
from pathlib import Path

install, expect = Path(sys.argv[1]), Path(sys.argv[2])

def pcm(path):
    with wave.open(str(path), "rb") as w:
        return w.readframes(w.getnframes())

for n in ("02", "03"):
    got = pcm(install / "music" / f"track{n}.wav")
    want = (expect / f"track{n}.pcm").read_bytes()
    if got != want:
        raise SystemExit(f"isoinfo-fallback track{n} pcm mismatch")
PY

# --- unshield missing, toolbox disabled: the Fedora install command is exact ---
notools=$work/bin-nounshield
mkdir -p "$notools"
for tool in python3 isoinfo 7z flac cp mv mkdir rm chmod df awk sed grep tr head tail find cksum cut wc cmp date cat dirname; do
  command -v "$tool" >/dev/null 2>&1 || continue
  ln -s "$(command -v "$tool")" "$notools/$tool"
done
bundle5=$work/bundle-nounshield
mkdir -p "$bundle5"
cp "$root/launch-beatdown.sh" "$bundle5/launch-beatdown.sh"
chmod +x "$bundle5/launch-beatdown.sh"
nounshield_log=$work/nounshield.log
set +e
env PATH="$notools" HOME="$work/home-nounshield" "$dash_bin" "$script" \
  --bundle "$bundle5" --no-toolbox --no-desktop \
  "$work/cab/BEATDOWN.cue" "$work/install-nounshield" >"$nounshield_log" 2>&1
nounshield_rc=$?
set -e
[ "$nounshield_rc" -ne 0 ] || fail "missing unshield with --no-toolbox exited 0"
grep -q 'sudo dnf install -y unshield flac genisoimage' "$nounshield_log" || {
  cat "$nounshield_log" >&2
  fail "missing unshield did not print the Fedora install command"
}
grep -q '7za 16.02' "$nounshield_log" || fail "missing unshield did not mention broken 7za"
grep -q 'genisoimage' "$nounshield_log" || fail "missing unshield did not name genisoimage"
grep -q '\-\-no-toolbox' "$nounshield_log" || fail "missing unshield did not mention --no-toolbox"
grep -q 'dnf install bchunk' "$nounshield_log" && fail "install hint still requires bchunk"
grep -q 'dnf install 7zip' "$nounshield_log" && fail "install hint still names the 7zip package"
[ ! -d "$work/install-nounshield/data" ] || fail "data was installed without unshield"

echo "setup-from-disc synthetic disc: ok"
