#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KDIR="$ROOT/kernel-headers-generic/usr/src/linux-headers-5.15.0-202-generic"

export PATH="$ROOT/toolchain/usr/bin:/usr/bin:/bin"
export LD_LIBRARY_PATH="$ROOT/toolchain/usr/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-

# Reuse the shared driver source.
cp /home/tharun/workspaces/my_experiments/qemu_exp/driver/pcie_ep_demo.c "$ROOT/driver/pcie_ep_demo.c"

make -C "$KDIR" M="$ROOT/driver" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules
echo "Driver build complete: $ROOT/driver/pcie_ep_demo.ko"
file "$ROOT/driver/pcie_ep_demo.ko"
