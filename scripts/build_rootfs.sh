#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/rootfs"
OUT="$ROOT/initramfs.cpio.gz"
BUSYBOX="${BUSYBOX:-/usr/bin/busybox}"

if [ ! -x "$BUSYBOX" ]; then
    echo "busybox not found at $BUSYBOX" >&2
    exit 1
fi

# Refresh the driver module if it exists.
if [ -f "$ROOT/driver/pcie_ep_demo.ko" ]; then
    cp "$ROOT/driver/pcie_ep_demo.ko" "$STAGE/root/pcie_ep_demo.ko"
fi

# Ensure basic directories exist.
mkdir -p "$STAGE"/{bin,sbin,dev,proc,sys,tmp,root,lib,etc}

# Install busybox.
cp "$BUSYBOX" "$STAGE/bin/busybox"
chmod 755 "$STAGE/bin/busybox"

# Applet symlinks used by the init script and for manual experiments.
for applet in sh mount umount ls cat dmesg insmod rmmod lsmod mdev mkdir sleep echo grep awk sed; do
    ln -sf /bin/busybox "$STAGE/bin/$applet"
done
for applet in mdev; do
    ln -sf /bin/busybox "$STAGE/sbin/$applet"
done

# Optional: include lspci and its runtime dependencies.
if [ -x /usr/bin/lspci ]; then
    mkdir -p "$STAGE/usr/bin" "$STAGE/usr/share/misc" "$STAGE/lib64" "$STAGE/lib/x86_64-linux-gnu"
    cp /usr/bin/lspci "$STAGE/usr/bin/lspci"
    cp /usr/share/misc/pci.ids "$STAGE/usr/share/misc/pci.ids"
    for lib in libpci.so.3 libkmod.so.2 libc.so.6 libz.so.1 libudev.so.1 libzstd.so.1 liblzma.so.5 libcrypto.so.3; do
        if [ -e "/lib/x86_64-linux-gnu/$lib" ]; then
            cp -L "/lib/x86_64-linux-gnu/$lib" "$STAGE/lib/x86_64-linux-gnu/$lib"
        fi
    done
    if [ -e /lib64/ld-linux-x86-64.so.2 ]; then
        cp -L /lib64/ld-linux-x86-64.so.2 "$STAGE/lib64/ld-linux-x86-64.so.2"
    fi
fi

# Helper script for manual reruns.
cat > "$STAGE/root/run_test.sh" <<'EOF'
#!/bin/sh
echo "Reloading pcie_ep_demo driver..."
rmmod pcie_ep_demo 2>/dev/null
insmod /root/pcie_ep_demo.ko
EOF
chmod +x "$STAGE/root/run_test.sh"

# Build the initramfs.
cd "$STAGE"
find . -print0 | sort -z | cpio --null -o -H newc | gzip -9 > "$OUT"
echo "Created $OUT"
ls -lh "$OUT"
