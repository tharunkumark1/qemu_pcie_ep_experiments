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
bash -n /home/tharun/workspaces/my_experiments/qemu_exp/arm64/scripts/run_qemu.sh && echo syntax_ok