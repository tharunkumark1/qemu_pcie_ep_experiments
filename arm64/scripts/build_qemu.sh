#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/qemu-build"
SRC="$ROOT/../qemu-src/qemu-6.2.0"

export PATH="/home/tharun/workspaces/install/eda-env/bin:/home/tharun/workspaces/install/ninja/bin:$PATH"
export PKG_CONFIG=/home/tharun/workspaces/install/eda-env/bin/pkg-config.bin
export PKG_CONFIG_LIBDIR=/home/tharun/workspaces/install/qemu-dev/usr/lib/x86_64-linux-gnu/pkgconfig

mkdir -p "$BUILD"
cd "$BUILD"

"$SRC/configure" \
  --target-list=aarch64-softmmu \
  --disable-werror \
  --disable-docs \
  --disable-gtk \
  --disable-sdl \
  --disable-spice \
  --disable-libusb \
  --disable-gnutls \
  --disable-slirp

ninja -j4
echo "QEMU build complete: $BUILD/qemu-system-aarch64"
