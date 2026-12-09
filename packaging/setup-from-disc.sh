#!/bin/sh
# setup-from-disc.sh - turn a Beatdown (1999) CD image (BIN/CUE) into a ready-to-run
# install for beatdown-engine. No root needed once the tools below are installed.
#
#   ./setup-from-disc.sh [options] /path/to/BEATDOWN.cue [install_dir]
#
# Run it from the extracted engine bundle folder (the one with launch-beatdown.sh).
# The disc image is only read, never changed. Re-running is safe: finished steps are
# skipped, and a different disc image redoes them.
#
# Result, under install_dir (default $XDG_DATA_HOME/beatdown/game):
#   data/    the game files (the InstallShield "Program Executable Files" group
#            from DATA1.CAB on the disc; this is what --data / data= wants)
#   music/   CD audio tracks as trackNN.flac (or trackNN.wav), NN = disc track number
#   movies/  the Smacker intros from the disc's VIDIWELL folder
# and a beatdown.conf next to launch-beatdown.sh pointing at those three.
#
# Needs (Fedora): sudo dnf install bchunk unshield 7zip flac
# (flac is optional; without it music stays wav, about twice the size.)
#
# --skip-data is test-only. It skips the InstallShield unpack so a generated
# disc image that has a placeholder DATA1.CAB (not a real cabinet) can still
# exercise movies, music and beatdown.conf. It does not install the game.

set -eu

PROG=${0##*/}
INSTALL_DEFAULT="${XDG_DATA_HOME:-${HOME:-/tmp}/.local/share}/beatdown/game"

say() { printf '%s\n' "$*"; }
warn() { printf '%s: %s\n' "$PROG" "$*" >&2; }
die() { warn "$*"; exit 1; }

usage() {
  cat <<USAGE
usage: $PROG [options] DISC.cue|DISC.bin [install_dir]

  install_dir     where data/, music/ and movies/ go (default: $INSTALL_DEFAULT)

options:
  --bundle DIR    engine bundle folder holding launch-beatdown.sh (default: the
                  folder this script is in, else the current folder)
  --wav           keep music as wav even if a flac encoder is installed
  --no-desktop    do not install the KDE/desktop launcher entry
  --skip-data     test-only: do not unpack DATA1.CAB. Movies, music and
                  beatdown.conf still run. The data track must still contain
                  DATA1.CAB so an ISO reader can be chosen. Not a real install.
  -h, --help      this text
USAGE
}

KEEP_WAV=0
DESKTOP=1
SKIP_DATA=0
BUNDLE=
while [ $# -gt 0 ]; do
  case $1 in
    -h|--help) usage; exit 0 ;;
    --bundle) [ $# -ge 2 ] || die "--bundle needs a folder"; BUNDLE=$2; shift 2 ;;
    --wav) KEEP_WAV=1; shift ;;
    --no-desktop) DESKTOP=0; shift ;;
    --skip-data) SKIP_DATA=1; shift ;;
    --) shift; break ;;
    -*) usage >&2; die "unknown option: $1" ;;
    *) break ;;
  esac
done
if [ $# -lt 1 ] || [ $# -gt 2 ]; then usage >&2; exit 2; fi
DISC_ARG=$1
INSTALL=${2:-$INSTALL_DEFAULT}

abspath_dir() { (CDPATH='' cd -- "$1" 2>/dev/null && pwd) || return 1; }

# ---- engine bundle (where beatdown.conf goes) --------------------------------
SELF_DIR=$(abspath_dir "$(dirname -- "$0")") || SELF_DIR=
if [ -n "$BUNDLE" ]; then
  BUNDLE=$(abspath_dir "$BUNDLE") || die "bundle folder not found: $BUNDLE"
elif [ -n "$SELF_DIR" ] && [ -f "$SELF_DIR/launch-beatdown.sh" ]; then
  BUNDLE=$SELF_DIR
elif [ -f "$PWD/launch-beatdown.sh" ]; then
  BUNDLE=$PWD
else
  die "launch-beatdown.sh not found. Run this from the extracted engine bundle folder, or pass --bundle DIR."
fi
[ -f "$BUNDLE/launch-beatdown.sh" ] || die "no launch-beatdown.sh in $BUNDLE"

# ---- tools ---------------------------------------------------------------------
have() { command -v "$1" >/dev/null 2>&1; }

# Any one of these can read the ISO9660 data track without root. This disc has a
# malformed Joliet table that bsdtar lists as empty, so 7-Zip goes first and the
# real choice is made later by trying each tool on the actual image.
ISO_CANDIDATES=
for t in 7zz 7z 7za isoinfo bsdtar; do
  if have "$t"; then ISO_CANDIDATES="$ISO_CANDIDATES $t"; fi
done
FLAC_TOOL=
if [ "$KEEP_WAV" -eq 0 ]; then
  if have flac; then FLAC_TOOL=flac; elif have ffmpeg; then FLAC_TOOL=ffmpeg; fi
fi

missing=
have bchunk || missing="$missing bchunk"
have unshield || missing="$missing unshield"
[ -n "$ISO_CANDIDATES" ] || missing="$missing 7zip"
if [ -n "$missing" ]; then
  warn "missing tools:$missing"
  warn "install them, then run this again (Fedora / Armada OS):"
  warn "  sudo dnf install bchunk unshield 7zip flac"
  warn "(flac is optional. If dnf is not usable on your install, 'rpm-ostree install' or a toolbox container work too.)"
  exit 1
fi
if [ -z "$FLAC_TOOL" ] && [ "$KEEP_WAV" -eq 0 ]; then
  warn "note: no flac encoder found, so music stays wav (about 550 MB). For smaller files: sudo dnf install flac"
fi

# ---- disc image -----------------------------------------------------------------
find_ci() { # dir name -> path of an entry whose name matches case-insensitively
  _d=$1; _n=$2
  [ -e "$_d/$_n" ] && { printf '%s\n' "$_d/$_n"; return 0; }
  for _f in "$_d"/*; do
    [ -e "$_f" ] || continue
    _b=${_f##*/}
    if [ "$(printf '%s' "$_b" | tr '[:upper:]' '[:lower:]')" = "$(printf '%s' "$_n" | tr '[:upper:]' '[:lower:]')" ]; then
      printf '%s\n' "$_f"; return 0
    fi
  done
  return 1
}

[ -f "$DISC_ARG" ] || die "disc image not found: $DISC_ARG"
DISC_DIR=$(abspath_dir "$(dirname -- "$DISC_ARG")")
DISC_NAME=${DISC_ARG##*/}
lower_ext=$(printf '%s' "${DISC_NAME##*.}" | tr '[:upper:]' '[:lower:]')
case $lower_ext in
  cue)
    CUE="$DISC_DIR/$DISC_NAME"
    binname=$(tr -d '\r' <"$CUE" | sed -n 's/^[[:space:]]*FILE[[:space:]]*"\(.*\)"[[:space:]].*$/\1/p')
    [ -n "$binname" ] || die "no FILE line in $CUE"
    [ "$(printf '%s\n' "$binname" | wc -l)" -eq 1 ] || die "this cue lists several .bin files; only a single-file BIN/CUE is supported"
    BIN=$(find_ci "$DISC_DIR" "${binname##*/}") || die "the cue points at '$binname' but it is not next to the cue"
    ;;
  bin|img)
    BIN="$DISC_DIR/$DISC_NAME"
    stem=${DISC_NAME%.*}
    CUE=$(find_ci "$DISC_DIR" "$stem.cue") || die "no $stem.cue next to $DISC_NAME"
    ;;
  *) die "give me the .cue (or the .bin): $DISC_ARG" ;;
esac
[ -f "$BIN" ] || die "image file missing: $BIN"
tr -d '\r' <"$CUE" | grep -qE 'TRACK 01 (MODE[12]/2352|MODE1/2048)' \
  || die "track 1 in $CUE is not a data track bchunk can read (MODE1/2352, MODE2/2352 or MODE1/2048)"
N_AUDIO=$(tr -d '\r' <"$CUE" | grep -c '^[[:space:]]*TRACK [0-9][0-9]* AUDIO' || true)
[ "$N_AUDIO" -ge 1 ] || die "the cue has no audio tracks"
BIN_BYTES=$(wc -c <"$BIN" | tr -d ' ')
SIG="bin=$BIN_BYTES head=$(head -c 1048576 "$BIN" | cksum | cut -d' ' -f1,2) cue=$(tr -d '\r' <"$CUE" | cksum | cut -d' ' -f1,2)"

# ---- install dir and step state ----------------------------------------------------
mkdir -p "$INSTALL" || die "cannot create $INSTALL"
INSTALL=$(abspath_dir "$INSTALL")
STAMPS="$INSTALL/.setup-stamps"
mkdir -p "$STAMPS"
DATA_DIR="$INSTALL/data"
MUSIC_DIR="$INSTALL/music"
MOVIES_DIR="$INSTALL/movies"

has_ci_file() { # dir name
  [ -n "$(find "$1" -maxdepth 1 -iname "$2" 2>/dev/null | head -n 1)" ]
}
data_ok() { [ -d "$DATA_DIR" ] && has_ci_file "$DATA_DIR" 'BEATDOWN.DAT' && [ -d "$DATA_DIR/maps" ] && [ -d "$DATA_DIR/res" ]; }
movies_ok() { [ -d "$MOVIES_DIR" ] && [ -n "$(find "$MOVIES_DIR" -maxdepth 1 -iname '*.smk' | head -n 1)" ]; }
music_ok() {
  [ -d "$MUSIC_DIR" ] || return 1
  _i=2
  while [ "$_i" -le $((N_AUDIO + 1)) ]; do
    _n=$(printf '%02d' "$_i")
    [ -s "$MUSIC_DIR/track$_n.flac" ] || [ -s "$MUSIC_DIR/track$_n.wav" ] || return 1
    _i=$((_i + 1))
  done
}
step_done() { # name okfunc
  [ -f "$STAMPS/$1" ] && [ "$(cat "$STAMPS/$1")" = "$SIG" ] && "$2"
}
refuse_foreign() { # dir stepname: existing dir that this script did not make
  if [ -e "$1" ] && [ ! -f "$STAMPS/$2" ]; then
    die "$1 already exists but was not made by this script. Move it away or pick another install_dir."
  fi
}

NEED_DATA=1; NEED_MOVIES=1; NEED_MUSIC=1
step_done data data_ok && NEED_DATA=0
step_done movies movies_ok && NEED_MOVIES=0
step_done music music_ok && NEED_MUSIC=0
# test-only: leave data/ untouched. See --skip-data in the header.
if [ "$SKIP_DATA" -eq 1 ]; then NEED_DATA=0; fi
[ "$NEED_DATA" -eq 1 ] && refuse_foreign "$DATA_DIR" data
[ "$NEED_MOVIES" -eq 1 ] && refuse_foreign "$MOVIES_DIR" movies
[ "$NEED_MUSIC" -eq 1 ] && refuse_foreign "$MUSIC_DIR" music

say "disc:    $BIN"
say "install: $INSTALL"
say "bundle:  $BUNDLE"

# ---- temp dir (inside install_dir: /tmp is a RAM disk on Fedora) ------------------------
W="$INSTALL/.work.$$"
cleanup() { rm -rf "$W"; }
trap cleanup EXIT
trap 'warn "interrupted"; exit 130' INT TERM HUP
# clear leftovers of earlier crashed runs (only our own .work.* dirs)
for old in "$INSTALL"/.work.*; do
  [ -d "$old" ] && [ "$old" != "$W" ] && rm -rf "$old"
done
mkdir "$W"

run_logged() { # logname cmd...
  _log="$W/$1.log"; shift
  if ! "$@" >"$_log" 2>&1; then
    warn "command failed: $*"
    tail -n 15 "$_log" >&2 || true
    exit 1
  fi
}

# ---- 1. split the image ---------------------------------------------------------------------
if [ "$NEED_DATA" -eq 1 ] || [ "$NEED_MOVIES" -eq 1 ] || [ "$NEED_MUSIC" -eq 1 ]; then
  need_kb=$((BIN_BYTES / 1024 + 204800))
  avail_kb=$(df -Pk "$INSTALL" 2>/dev/null | awk 'NR==2 {print $4}')
  case ${avail_kb:-} in
    ''|*[!0-9]*) ;;
    *) if [ "$avail_kb" -lt "$need_kb" ]; then
         die "not enough free space in $INSTALL: need about $((need_kb / 1024)) MB, have $((avail_kb / 1024)) MB"
       fi ;;
  esac
  if [ "$NEED_MUSIC" -eq 1 ]; then
    say "[1/4] splitting the disc image: data track and $N_AUDIO audio tracks (about a minute)"
    cp "$CUE" "$W/disc.cue"
  else
    say "[1/4] splitting the disc image: data track only"
    tr -d '\r' <"$CUE" | awk '/^[[:space:]]*TRACK / { n++ } n < 2' >"$W/disc.cue"
  fi
  run_logged bchunk bchunk -w "$BIN" "$W/disc.cue" "$W/disc"
  ISO="$W/disc01.iso"
  [ -s "$ISO" ] || die "bchunk did not make the data track"
else
  say "[1/4] nothing to split, everything is already installed"
fi

# ---- ISO9660 access without root --------------------------------------------------------------
ISO_TOOL=
norm_path() { sed -e 's/;[0-9]*$//' -e 's#^\./##' -e 's#^/##'; }
iso_list() { # prints raw member names
  case $ISO_TOOL in
    bsdtar) bsdtar -tf "$ISO" ;;
    7z|7zz|7za) "$ISO_TOOL" l -slt -ba "$ISO" | sed -n 's/^Path = //p' ;;
    isoinfo) isoinfo -i "$ISO" -f ;;
  esac
}
iso_get() { # raw dest
  mkdir -p "$(dirname "$2")"
  case $ISO_TOOL in
    bsdtar) bsdtar -xOf "$ISO" "$1" >"$2" ;;
    7z|7zz|7za) "$ISO_TOOL" e -y -bd -so "$ISO" "$1" >"$2" 2>/dev/null ;;
    isoinfo) isoinfo -i "$ISO" -x "$1" >"$2" ;;
  esac
  [ -s "$2" ] || die "could not read $1 from the data track"
}
iso_find() { # ERE on the normalized path, case-insensitive; prints raw names
  iso_list | while IFS= read -r raw; do
    if printf '%s\n' "$raw" | norm_path | grep -qi -- "$1"; then printf '%s\n' "$raw"; fi
  done
}

pick_iso_tool() {
  [ -n "${ISO:-}" ] || return 0
  # bsdtar lists this disc as empty, so a tool counts only when it shows files.
  # A listing with no DATA1.CAB is a readable track of the wrong disc, which is
  # a different failure from "none of these tools can read the image".
  saw_listing=
  for ISO_TOOL in $ISO_CANDIDATES; do
    list=$(iso_list 2>/dev/null | norm_path || true)
    if printf '%s\n' "$list" | grep -qi '^data1\.cab$'; then return 0; fi
    if [ -n "$list" ]; then saw_listing=1; fi
  done
  ISO_TOOL=
  if [ -n "$saw_listing" ]; then
    die "the data track has no DATA1.CAB - is this the Beatdown install disc?"
  fi
  die "none of ($ISO_CANDIDATES) could read the data track. Try: sudo dnf install 7zip"
}
if [ "$NEED_DATA" -eq 1 ] || [ "$NEED_MOVIES" -eq 1 ]; then pick_iso_tool; fi

# ---- 2. game data from the InstallShield cabinet ----------------------------------------------------
if [ "$NEED_DATA" -eq 1 ]; then
  say "[2/4] game data: reading DATA1.CAB from the data track and unpacking it (unshield)"
  mkdir "$W/cab"
  for want in data1.cab data1.hdr; do
    raw=$(iso_find "^$(printf '%s' "$want" | sed 's/\./\\./')\$" | head -n 1)
    [ -n "$raw" ] || die "the data track has no $want - is this the Beatdown install disc?"
    name=$(printf '%s\n' "$raw" | norm_path)
    iso_get "$raw" "$W/cab/$name"
  done
  mkdir "$W/unshield"
  cab=$(find "$W/cab" -maxdepth 1 -iname 'data1.cab' | head -n 1)
  run_logged unshield unshield -d "$W/unshield" x "$cab"
  src=$(find "$W/unshield" -maxdepth 1 -type d -iname 'Program_Executable_Files' | head -n 1)
  [ -n "$src" ] || die "the cabinet has no Program_Executable_Files group"
  has_ci_file "$src" 'BEATDOWN.DAT' || die "BEATDOWN.DAT is missing from the unpacked game files"
  rm -rf "$DATA_DIR"
  mv "$src" "$DATA_DIR"
  chmod -R u+rwX,go+rX "$DATA_DIR"
  printf '%s\n' "$SIG" >"$STAMPS/data"
  say "      $(find "$DATA_DIR" -type f | wc -l | tr -d ' ') files in $DATA_DIR"
elif [ "$SKIP_DATA" -eq 1 ]; then
  say "[2/4] game data: skipped (--skip-data)"
else
  say "[2/4] game data: already installed, skipped"
fi

# ---- 3. movies ------------------------------------------------------------------------------------
if [ "$NEED_MOVIES" -eq 1 ]; then
  say "[3/4] movies: copying the Smacker intros from VIDIWELL"
  mkdir "$W/movies"
  count=0
  iso_find '^vidiwell/[^/]*\.smk$' >"$W/movie.list"
  while IFS= read -r raw; do
    [ -n "$raw" ] || continue
    iso_get "$raw" "$W/movies/$(printf '%s\n' "$raw" | norm_path | sed 's#^.*/##')"
    count=$((count + 1))
  done <"$W/movie.list"
  [ "$count" -ge 1 ] || die "no .smk movies found in VIDIWELL on the disc"
  rm -rf "$MOVIES_DIR"
  mv "$W/movies" "$MOVIES_DIR"
  printf '%s\n' "$SIG" >"$STAMPS/movies"
  say "      $count movies in $MOVIES_DIR"
else
  say "[3/4] movies: already installed, skipped"
fi

# ---- 4. music ------------------------------------------------------------------------------------
encode_flac() { # in.wav out.flac
  case $FLAC_TOOL in
    flac) flac -s -8 -f -o "$2" "$1" && flac -s -t "$2" ;;
    ffmpeg) ffmpeg -v error -y -i "$1" -c:a flac "$2" ;;
  esac
}
if [ "$NEED_MUSIC" -eq 1 ]; then
  if [ -n "$FLAC_TOOL" ]; then
    say "[4/4] music: converting audio tracks 2-$((N_AUDIO + 1)) to flac ($FLAC_TOOL)"
  else
    say "[4/4] music: keeping audio tracks 2-$((N_AUDIO + 1)) as wav"
  fi
  mkdir "$W/music"
  i=2
  while [ "$i" -le $((N_AUDIO + 1)) ]; do
    n=$(printf '%02d' "$i")
    wav="$W/disc$n.wav"
    [ -s "$wav" ] || die "bchunk did not make audio track $n"
    if [ -n "$FLAC_TOOL" ]; then
      encode_flac "$wav" "$W/music/track$n.flac" || die "flac encode failed for track $n"
      rm -f "$wav"
    else
      mv "$wav" "$W/music/track$n.wav"
    fi
    i=$((i + 1))
  done
  rm -rf "$MUSIC_DIR"
  mv "$W/music" "$MUSIC_DIR"
  printf '%s\n' "$SIG" >"$STAMPS/music"
  say "      $N_AUDIO tracks in $MUSIC_DIR"
else
  say "[4/4] music: already installed, skipped"
fi

# ---- beatdown.conf ---------------------------------------------------------------------------------
CONF="$BUNDLE/beatdown.conf"
{
  if [ -f "$CONF" ]; then
    tr -d '\r' <"$CONF" | grep -v -E '^[[:space:]]*(data|music|movies)[[:space:]]*=' || true
  else
    echo "# written by $PROG - paths to your Beatdown game files, CD tracks and movies"
  fi
  echo "data=$DATA_DIR"
  echo "music=$MUSIC_DIR"
  echo "movies=$MOVIES_DIR"
} >"$W/beatdown.conf"
if [ -f "$CONF" ] && cmp -s "$W/beatdown.conf" "$CONF"; then
  say "config:  $CONF is already up to date"
else
  if [ -f "$CONF" ]; then
    bak="$CONF.bak"
    [ -e "$bak" ] && bak="$CONF.bak.$(date +%Y%m%d%H%M%S)"
    cp -p "$CONF" "$bak"
    say "config:  kept the old one as $bak"
  fi
  cp "$W/beatdown.conf" "$CONF"
  say "config:  wrote $CONF"
fi

# ---- desktop entry (KDE / app launcher; Steam Game Mode uses the Steam entry below) ----------------
if [ "$DESKTOP" -eq 1 ]; then
  APPS="${XDG_DATA_HOME:-${HOME:-/tmp}/.local/share}/applications"
  case $BUNDLE in
    *[\"\$\`\\%]*)
      warn "bundle path has a quote, \$, backtick, backslash or % in it; skipping the desktop entry"
      ;;
    *)
      mkdir -p "$APPS"
      cat >"$W/beatdown.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=Beatdown
GenericName=Beatdown engine
Comment=Clean-room Beatdown engine. Bring your own legally owned game files.
Exec="$BUNDLE/launch-beatdown.sh"
Path=$BUNDLE
Terminal=false
Categories=Game;
StartupNotify=false
Icon=applications-games
DESK
      if [ -f "$APPS/beatdown.desktop" ] && cmp -s "$W/beatdown.desktop" "$APPS/beatdown.desktop"; then
        say "desktop: $APPS/beatdown.desktop is already up to date"
      else
        cp "$W/beatdown.desktop" "$APPS/beatdown.desktop"
        chmod 644 "$APPS/beatdown.desktop"
        if have update-desktop-database; then update-desktop-database "$APPS" >/dev/null 2>&1 || true; fi
        say "desktop: installed $APPS/beatdown.desktop"
      fi
      ;;
  esac
fi

chmod +x "$BUNDLE/launch-beatdown.sh" 2>/dev/null || true

cat <<DONE

done. your game is set up under $INSTALL

to play from Steam / Game Mode on the Retroid Pocket 6:
  1. switch to Desktop Mode and open Steam.
  2. Games > Add a Non-Steam Game to My Library > Browse.
  3. change the file filter to "All Files" and pick:
       $BUNDLE/launch-beatdown.sh
     then Add Selected Programs.
  4. right-click it in the library > Properties: set START IN to
       $BUNDLE
     and the name to Beatdown.
  5. back in Game Mode, Beatdown is under Non-Steam. no launch options needed.

or from a terminal:  $BUNDLE/launch-beatdown.sh
DONE
