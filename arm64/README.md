# ARM64 + SMMUv3 PCIe Endpoint Demo

This subtree reuses the shared QEMU 6.2.0 source and `hw/misc/pcie_ep_demo.c`,
but builds an AArch64 guest with an SMMUv3 IOMMU. The x86 setup is untouched.

## Layout

```text
arm64/
  kernel/                  extracted ARM64 kernel
  kernel-headers-generic/  ARM64 kernel headers
  toolchain/               aarch64-linux-gnu gcc/binutils
  qemu-build/              aarch64-softmmu QEMU
  driver/                  same driver built for ARM64
  rootfs/                  ARM64 busybox initramfs staging
  initramfs.cpio.gz        generated guest image
  scripts/                 helper scripts
  README.md
```

## 1. Build QEMU

Already done if `qemu-build/qemu-system-aarch64` exists.

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/arm64
../../qemu-build/../qemu-build/qemu-system-aarch64 --version
```

If rebuilding:

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/arm64
mkdir -p qemu-build
cd qemu-build
../../qemu-src/qemu-6.2.0/configure --target-list=aarch64-softmmu --disable-werror --disable-docs --disable-gtk --disable-sdl --disable-spice --disable-libusb --disable-gnutls --disable-slirp
ninja -j4
```

## 2. Build the driver

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/arm64
make -C driver
file driver/pcie_ep_demo.ko
```

The Makefile sets `PATH`, `LD_LIBRARY_PATH`, `ARCH=arm64`, and `CROSS_COMPILE=aarch64-linux-gnu-`.

## 3. Build the guest

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/arm64
# rootfs/ already staged; rebuild after driver changes:
cp driver/pcie_ep_demo.ko rootfs/root/pcie_ep_demo.ko
cd rootfs
find . -print0 | sort -z | cpio --null -o -H newc | gzip -9 > ../initramfs.cpio.gz
cd ..
```

## 4. Run QEMU with SMMUv3

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/arm64
./qemu-build/qemu-system-aarch64 \
  -machine virt,iommu=smmuv3,accel=tcg \
  -cpu max \
  -m 512 \
  -nographic \
  -kernel kernel/boot/vmlinuz-5.15.0-202-generic \
  -initrd initramfs.cpio.gz \
  -append "console=ttyAMA0,115200 rdinit=/init module.sig_enforce=0" \
  -device pcie-root-port,id=rp0,chassis=1,slot=1 \
  -device pcie-ep-demo,bus=rp0
```

Exit QEMU with `Ctrl-A` then `X`.

## 5. Observe

Inside the guest:

```sh
dmesg | grep -i smmu
ls /sys/kernel/iommu_groups
dmesg | grep pcie_ep_demo
```

Expected:
- `arm-smmu-v3 ...` probe messages
- IOMMU groups present
- `pcie_ep_demo ... DMA verification: PASS (256 bytes match)`
EOF
cat > /home/tharun/workspaces/my_experiments/qemu_exp/arm64/scripts/run_qemu.sh <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
exec "$ROOT/qemu-build/qemu-system-aarch64" \
  -machine virt,iommu=smmuv3,accel=tcg \
  -cpu max \
  -m 512 \
  -nographic \
  -kernel "$ROOT/kernel/boot/vmlinuz-5.15.0-202-generic" \
  -initrd "$ROOT/initramfs.cpio.gz" \
  -append "console=ttyAMA0,115200 rdinit=/init module.sig_enforce=0" \
  -device pcie-root-port,id=rp0,chassis=1,slot=1 \
  -device pcie-ep-demo,bus=rp0
EOF
chmod +x /home/tharun/workspaces/my_experiments/qemu_exp/arm64/scripts/run_qemu.sh
echo done