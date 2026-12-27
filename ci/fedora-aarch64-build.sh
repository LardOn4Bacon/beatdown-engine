#!/bin/bash
# Build beatdown inside Fedora 44 aarch64 and stage a relocatable tree.
# SDL 2.32.10 is built from source. Fedora's SDL2 package is sdl2-compat,
# which has no Wayland or KMSDRM driver. No game data is packaged.
set -euo pipefail

if [ "$(uname -m)" != "aarch64" ]; then
  echo "This script must run on aarch64 (got $(uname -m))." >&2
  exit 1
fi

export CMAKE_POLICY_VERSION_MINIMUM=3.5

dnf install -y --setopt=install_weak_deps=False \
  gcc-c++ cmake pkgconf-pkg-config make python3 \
  wayland-devel wayland-protocols-devel libxkbcommon-devel libdecor-devel \
  libX11-devel libXext-devel libXcursor-devel libXfixes-devel libXi-devel \
  libXrandr-devel libXScrnSaver-devel libXrender-devel \
  libdrm-devel mesa-libgbm-devel mesa-libEGL-devel mesa-libGL-devel \
  pulseaudio-libs-devel alsa-lib-devel \
  patchelf binutils file which curl ca-certificates tar gzip desktop-file-utils

sdl_ver=2.32.10
curl -fL --retry 3 -o /tmp/SDL2.tar.gz \
  "https://github.com/libsdl-org/SDL/releases/download/release-${sdl_ver}/SDL2-${sdl_ver}.tar.gz"
rm -rf "/tmp/SDL2-${sdl_ver}" /tmp/sdl2-build
tar -xzf /tmp/SDL2.tar.gz -C /tmp
cmake -S "/tmp/SDL2-${sdl_ver}" -B /tmp/sdl2-build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr/local \
  -DSDL_SHARED=ON \
  -DSDL_STATIC=OFF \
  -DSDL_TEST=OFF \
  -DSDL_TESTS=OFF \
  -DSDL_WAYLAND=ON \
  -DSDL_KMSDRM=ON \
  -DSDL_X11=ON \
  -DSDL_OPENGL=ON \
  -DSDL_OPENGLES=ON \
  -DSDL_VULKAN=OFF \
  -DSDL_PIPEWIRE=OFF \
  -DSDL_PULSEAUDIO=ON \
  -DSDL_ALSA=ON \
  -DSDL_JACK=OFF
cmake --build /tmp/sdl2-build -j"$(nproc)"
cmake --install /tmp/sdl2-build
export CMAKE_PREFIX_PATH=/usr/local
export PKG_CONFIG_PATH="/usr/local/lib64/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

cat >/tmp/sdl-drivers.c <<'EOF'
#include <SDL.h>
#include <stdio.h>
#include <string.h>
int main(void) {
  int n = SDL_GetNumVideoDrivers();
  int wayland = 0, kms = 0, dummy = 0;
  for (int i = 0; i < n; i++) {
    const char *name = SDL_GetVideoDriver(i);
    puts(name);
    if (strcmp(name, "wayland") == 0) wayland = 1;
    if (strcmp(name, "KMSDRM") == 0) kms = 1;
    if (strcmp(name, "dummy") == 0) dummy = 1;
  }
  return wayland && kms && dummy ? 0 : 1;
}
EOF
gcc -o /tmp/sdl-drivers /tmp/sdl-drivers.c \
  -I/usr/local/include/SDL2 -L/usr/local/lib64 -Wl,-rpath,/usr/local/lib64 -lSDL2
echo "SDL 2.32 video drivers:"
/tmp/sdl-drivers
if strings /usr/local/lib64/libSDL2-2.0.so.0 | grep -q 'Failed loading SDL3'; then
  echo "Installed SDL is still sdl2-compat." >&2
  exit 1
fi

src=/tmp/beatdown-src
rm -rf "$src"
mkdir -p "$src"
cp -a /src/. "$src/"
cd "$src"

sdl_cmake=$(find /usr/local \( -name SDL2Config.cmake -o -name sdl2-config.cmake \) -printf '%h\n' -quit)
if [ -z "$sdl_cmake" ]; then
  echo "SDL2 CMake package was not installed under /usr/local" >&2
  exit 1
fi
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/usr/local \
  -DSDL2_DIR="$sdl_cmake"
cmake --build build -j"$(nproc)"
BEATDOWN_TEST_TRACE=1 stdbuf -oL -eL ctest --test-dir build --output-on-failure
./build/gen_fixtures /tmp/ci-fixtures
./build/beatdown --headless --base 640x480 \
  --data /tmp/ci-fixtures --map maps/sample.map --units on --camera 0,0 \
  --screenshot /tmp/beatdown-shot.png
file /tmp/beatdown-shot.png | grep -q 'PNG image'
od -An -t x1 -N 8 /tmp/beatdown-shot.png | grep -q '89 50 4e 47'
./build/beatdown --headless \
  --data /tmp/ci-fixtures \
  --anim-test /tmp/anim-sheet.png --anim-bank 0 --anim-time 0
file /tmp/anim-sheet.png | grep -q 'PNG image'

if ! ldd build/beatdown | grep -E -q '/usr/local/.*/libSDL2'; then
  echo "beatdown was not linked to /usr/local SDL 2.32." >&2
  ldd build/beatdown >&2 || true
  exit 1
fi

stage=/tmp/bd-stage
rm -rf "$stage"
mkdir -p "$stage"
cp build/beatdown "$stage/beatdown"
cp config/bindings.cfg "$stage/bindings.cfg"
cp launch-beatdown.sh "$stage/launch-beatdown.sh"
cp launch-beatdown-gamescope.sh "$stage/launch-beatdown-gamescope.sh"
cp packaging/setup-from-disc.sh "$stage/setup-from-disc.sh"
cp packaging/install-steam-shortcut.sh "$stage/install-steam-shortcut.sh"
cp packaging/steam_shortcut.py "$stage/steam_shortcut.py"
cp packaging/beatdown.desktop "$stage/beatdown.desktop"
cp packaging/beatdown-gamescope.desktop "$stage/beatdown-gamescope.desktop"
desktop-file-validate packaging/beatdown.desktop "$stage/beatdown.desktop"
desktop-file-validate packaging/beatdown-gamescope.desktop "$stage/beatdown-gamescope.desktop"
cp beatdown.conf.example "$stage/beatdown.conf.example"
cp docs/DEVICE.md "$stage/DEVICE.md"
chmod +x "$stage/beatdown" "$stage/launch-beatdown.sh" "$stage/launch-beatdown-gamescope.sh" "$stage/setup-from-disc.sh" "$stage/install-steam-shortcut.sh"
file "$stage/beatdown" | grep -q 'ARM aarch64'

is_system_lib() {
  case "$(basename "$1")" in
    libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|libresolv.so.*|libutil.so.*|libgcc_s.so.*|libstdc++.so.*|libcrypt.so.*|ld-linux*)
      return 0 ;;
    libGL.so*|libGLdispatch.so*|libGLX.so*|libOpenGL.so*|libEGL.so*|libdrm.so*|libgbm.so*|libglapi.so*|libvulkan.so*)
      return 0 ;;
    libX11.so*|libXext.so*|libXinerama.so*|libXft.so*|libXrandr.so*|libXcursor.so*|libXfixes.so*|libXi.so*|libXrender.so*|libXss.so*|libxcb*.so*|libXau.so*|libXdmcp.so*)
      return 0 ;;
    libwayland*.so*|libxkbcommon*.so*|libdecor*.so*)
      return 0 ;;
    libpulse.so*|libpulse-simple.so*|libasound.so*|libdbus-1.so*|libudev.so*|libsndfile.so*|libasyncns.so*|libapparmor.so*|libcap.so*|libz.so*|libzstd.so*|libffi.so*|libpcre*.so*|libselinux.so*|libmount.so*|libblkid.so*)
      return 0 ;;
    *)
      return 1 ;;
  esac
}

copy_lib() {
  local lib="$1" real soname dest
  [ -n "$lib" ] && [ -e "$lib" ] || return 0
  if is_system_lib "$lib"; then
    return 0
  fi
  real=$(readlink -f "$lib")
  [ -f "$real" ] || return 0
  if is_system_lib "$real"; then
    return 0
  fi
  soname=$(readelf -d "$real" | awk '/SONAME/ { print $NF }' | tr -d '[]' || true)
  if [ -z "$soname" ]; then
    soname=$(basename "$real")
  fi
  if is_system_lib "$soname"; then
    return 0
  fi
  dest="$stage/$soname"
  if [ -f "$dest" ] && [ ! -L "$dest" ]; then
    return 0
  fi
  rm -f "$dest"
  cp -L -- "$real" "$dest"
  chmod a+rX "$dest"
}

bundle_from() {
  local target="$1" lib
  [ -f "$target" ] || return 0
  while IFS= read -r lib; do
    copy_lib "$lib"
  done < <(ldd "$target" | awk '/=> \// { print $3 }')
}

before=0
for _ in 1 2 3 4 5 6 7 8; do
  bundle_from "$stage/beatdown"
  for lib in "$stage"/*.so*; do
    [ -f "$lib" ] || continue
    bundle_from "$lib"
  done
  after=$(find "$stage" -maxdepth 1 -type f -name '*.so*' | wc -l)
  if [ "$after" = "$before" ]; then
    break
  fi
  before=$after
done

if find "$stage" -maxdepth 1 -type l -name '*.so*' | grep -q .; then
  echo "staged shared libraries still contain symlinks" >&2
  find "$stage" -maxdepth 1 -type l -name '*.so*' -ls >&2
  exit 1
fi
if [ ! -f "$stage/libSDL2-2.0.so.0" ] || [ -L "$stage/libSDL2-2.0.so.0" ]; then
  echo "libSDL2-2.0.so.0 was not bundled as a real file." >&2
  exit 1
fi
if strings "$stage/libSDL2-2.0.so.0" | grep -q 'Failed loading SDL3'; then
  echo "The staged SDL2 is sdl2-compat." >&2
  exit 1
fi

patchelf --set-rpath '$ORIGIN' "$stage/beatdown"
for lib in "$stage"/*.so*; do
  [ -f "$lib" ] || continue
  patchelf --set-rpath '$ORIGIN' "$lib"
done
if ! readelf -d "$stage/beatdown" | grep -F -q '$ORIGIN'; then
  echo "beatdown is missing RPATH \$ORIGIN" >&2
  exit 1
fi

check_needed() {
  local target="$1" needed
  while IFS= read -r needed; do
    [ -n "$needed" ] || continue
    if is_system_lib "$needed"; then
      continue
    fi
    if [ ! -f "$stage/$needed" ] || [ -L "$stage/$needed" ]; then
      echo "Missing bundled dependency $needed (from $(basename "$target"))" >&2
      exit 1
    fi
  done < <(readelf -d "$target" | awk '/NEEDED/ { print $NF }' | tr -d '[]')
}
check_needed "$stage/beatdown"
for lib in "$stage"/*.so*; do
  [ -f "$lib" ] || continue
  check_needed "$lib"
done

echo "Bundled shared libraries:"
find "$stage" -maxdepth 1 -type f -name '*.so*' -printf '%f\n' | sort | tee "$stage/BUNDLED-LIBS.txt"

cat >"$stage/README.txt" <<'EOF'
Beatdown engine, Fedora 44 aarch64.
Clean-room build. This archive contains no game data.
Launch with ./launch-beatdown.sh from this directory.
Game Mode can also use ./launch-beatdown-gamescope.sh.
libSDL2-2.0.so.0 is a real file next to the binary (rpath $ORIGIN).
Mesa libGL / libEGL are not bundled; the device driver is used.
setup-from-disc.sh reads a BIN/CUE into data/, music/ and movies/ and writes beatdown.conf.
It splits the image with python3 (bchunk is not required). If unshield is missing
and toolbox is installed, it unpacks the cabinet inside toolbox beatdown-setup.
Fedora's toolbox image needs genisoimage for isoinfo; the 7zip package is not there.
Point --data, BEATDOWN_DATA, or beatdown.conf at Beatdown files you legally own.
music= in that file, or --music, is a folder of ripped wav, ogg, or flac tracks.
beatdown.desktop and launch-beatdown.sh stay together for KDE and for Steam.
install-steam-shortcut.sh registers a non-Steam shortcut and backs up shortcuts.vdf.
Options (music, sfx, skip intro, scale, FPS) are saved under the XDG config dir.
See DEVICE.md for the InputPlumber rear-button setup and a --bench measurement.
EOF

mkdir -p /out
tar -C "$stage" -czf /out/beatdown-fedora44-aarch64.tar.gz .
cp /tmp/beatdown-shot.png /out/headless-screenshot.png
echo "Wrote /out/beatdown-fedora44-aarch64.tar.gz"
tar -tzf /out/beatdown-fedora44-aarch64.tar.gz | head -40 || true
