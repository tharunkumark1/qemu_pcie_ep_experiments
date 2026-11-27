#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU="$ROOT/qemu-build/qemu-system-x86_64"
KERNEL="${KERNEL:-/home/tharun/workspaces/my_experiments/qemu_exp/vmlinuz/vmlinuz-6.8.0-138-generic}"
INITRD="$ROOT/initramfs.cpio.gz"

exec "$QEMU" \
  -machine q35,accel=kvm,kernel-irqchip=split \
  -cpu host \
  -m 512 \
  -nographic \
  -device intel-iommu,intremap=on,caching-mode=on,device-iotlb=on \
  -kernel "$KERNEL" \
  -initrd "$INITRD" \
  -append "console=ttyS0,115200 earlyprintk=serial nokaslr module.sig_enforce=0 rdinit=/init" \
  -device pcie-root-port,id=rp0,chassis=1,slot=1 
  #-device pcie-ep-demo,bus=rp0
EOF
chmod +x /home/tharun/workspaces/my_experiments/qemu_exp/scripts/run_qemu.sh
echo done