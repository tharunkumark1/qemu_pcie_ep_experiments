#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/rootfs"
OUT="$ROOT/initramfs.cpio.gz"

mkdir -p "$STAGE"/{bin,sbin,dev,proc,sys,tmp,root,lib,etc}

# Stage the ARM64 busybox binary.
if [ ! -x "$STAGE/bin/busybox" ]; then
    echo "Missing $STAGE/bin/busybox" >&2
    exit 1
fi
chmod 755 "$STAGE/bin/busybox"

for applet in sh mount umount ls cat dmesg insmod rmmod lsmod mdev mkdir sleep echo grep; do
    ln -sf /bin/busybox "$STAGE/bin/$applet"
done
ln -sf /bin/busybox "$STAGE/sbin/mdev"

# Optional: include lspci and its ARM64 runtime dependencies.
if [ -x /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/bin/lspci ]; then
    mkdir -p "$STAGE/usr/bin" "$STAGE/usr/share/misc" "$STAGE/lib" "$STAGE/lib/aarch64-linux-gnu" "$STAGE/usr/lib/aarch64-linux-gnu"
    cp /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/bin/lspci "$STAGE/usr/bin/lspci"
    cp /usr/share/misc/pci.ids "$STAGE/usr/share/misc/pci.ids"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/lib/ld-linux-aarch64.so.1 "$STAGE/lib/ld-linux-aarch64.so.1"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/lib/aarch64-linux-gnu/libc.so.6 "$STAGE/lib/aarch64-linux-gnu/libc.so.6"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/lib/aarch64-linux-gnu/libpci.so.3 "$STAGE/usr/lib/aarch64-linux-gnu/libpci.so.3"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/lib/aarch64-linux-gnu/libkmod.so.2 "$STAGE/usr/lib/aarch64-linux-gnu/libkmod.so.2"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/lib/aarch64-linux-gnu/libz.so.1 "$STAGE/lib/aarch64-linux-gnu/libz.so.1"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/lib/aarch64-linux-gnu/libudev.so.1 "$STAGE/usr/lib/aarch64-linux-gnu/libudev.so.1"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/lib/aarch64-linux-gnu/libzstd.so.1 "$STAGE/usr/lib/aarch64-linux-gnu/libzstd.so.1"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/lib/aarch64-linux-gnu/liblzma.so.5 "$STAGE/lib/aarch64-linux-gnu/liblzma.so.5"
    cp -L /home/tharun/workspaces/my_experiments/qemu_exp/arm64/lspci_stage/usr/lib/aarch64-linux-gnu/libcrypto.so.3 "$STAGE/usr/lib/aarch64-linux-gnu/libcrypto.so.3"
fi

# Stage the driver module.
if [ -f "$ROOT/driver/pcie_ep_demo.ko" ]; then
    cp "$ROOT/driver/pcie_ep_demo.ko" "$STAGE/root/pcie_ep_demo.ko"
fi

# Minimal init.
cat > "$STAGE/init" <<'EOF'
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev 2>/dev/null || /sbin/mdev -s

echo
echo "=== pcie-ep-demo ARM64 tiny Linux is up ==="
echo "Kernel: $(uname -r)"
echo

if [ -f /root/pcie_ep_demo.ko ]; then
    echo "Loading pcie_ep_demo.ko..."
    insmod /root/pcie_ep_demo.ko
fi

echo
echo "Useful commands:"
echo "  dmesg | grep pcie_ep_demo"
echo "  dmesg | grep -i smmu"
echo "  ls /sys/kernel/iommu_groups"
echo
exec /bin/sh
EOF

chmod +x "$STAGE/init"

cd "$STAGE"
find . -print0 | sort -z | cpio --null -o -H newc | gzip -9 > "$OUT"
echo "Created $OUT"
ls -lh "$OUT"
