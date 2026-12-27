#!/bin/bash
# Confirm the staged aarch64 bundle is relocatable. Uses readelf, not ldd,
# so a clean Fedora image does not need the device's Wayland/X11 stack.
set -euo pipefail

dnf install -y --setopt=install_weak_deps=False binutils file tar gzip

rm -rf /tmp/stage
mkdir -p /tmp/stage
tar -xzf /out/beatdown-fedora44-aarch64.tar.gz -C /tmp/stage

file /tmp/stage/beatdown | grep -q 'ARM aarch64'
readelf -d /tmp/stage/beatdown | grep -F -q '$ORIGIN'
test -f /tmp/stage/libSDL2-2.0.so.0
test ! -L /tmp/stage/libSDL2-2.0.so.0
test -x /tmp/stage/launch-beatdown.sh
test -x /tmp/stage/launch-beatdown-gamescope.sh
test -x /tmp/stage/setup-from-disc.sh
test -x /tmp/stage/install-steam-shortcut.sh
test -f /tmp/stage/steam_shortcut.py
test -f /tmp/stage/beatdown.desktop
test -f /tmp/stage/beatdown-gamescope.desktop
test -f /tmp/stage/bindings.cfg
test -f /tmp/stage/beatdown.conf.example

if strings /tmp/stage/libSDL2-2.0.so.0 | grep -q 'Failed loading SDL3'; then
  echo "staged SDL2 is sdl2-compat" >&2
  exit 1
fi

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

check_needed() {
  local target="$1" needed
  while IFS= read -r needed; do
    [ -n "$needed" ] || continue
    if is_system_lib "$needed"; then
      continue
    fi
    if [ ! -f "/tmp/stage/$needed" ] || [ -L "/tmp/stage/$needed" ]; then
      echo "Missing bundled dependency $needed" >&2
      exit 1
    fi
  done < <(readelf -d "$target" | awk '/NEEDED/ { print $NF }' | tr -d '[]')
}

check_needed /tmp/stage/beatdown
for lib in /tmp/stage/*.so*; do
  [ -f "$lib" ] || continue
  check_needed "$lib"
done

if tar -tzf /out/beatdown-fedora44-aarch64.tar.gz | grep -Ei '(^|/)([^/]+\.(smk|bik|wav|mp3|ogg|bmp|tga|pcx|pal|pak|iso|dat|exe|dll))$'; then
  echo "Refusing to publish an archive that contains game-data filenames." >&2
  exit 1
fi

echo "aarch64 bundle ok"
tar -tzf /out/beatdown-fedora44-aarch64.tar.gz | head -40 || true
