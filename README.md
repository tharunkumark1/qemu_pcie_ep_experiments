# PCIe Endpoint Demo on QEMU (x86)

This project is a small learning setup:

- a custom PCIe endpoint device model built into QEMU 6.2.0
- a tiny Linux guest built from the host kernel plus a busybox initramfs
- an out-of-tree PCI driver that exercises MMIO, interrupts, and DMA

The device prints every MMIO, config-space, and DMA transaction to QEMU stderr with the prefix `[pcie-ep-demo]`. The driver prints corresponding messages to the guest kernel log.

## Why `sudo` is sometimes needed

`/boot/vmlinuz-*` is normally mode `0600` and owned by root, so QEMU running as your
ordinary user cannot read it for `-kernel`. Make it readable once:

```bash
sudo chmod +r /boot/vmlinuz-6.8.0-138-generic  # only if using /boot directly
```

or copy it into the project with sudo and point `-kernel` at the copy.

## Directory layout

```text
qemu_exp/
  qemu-src/qemu-6.2.0/          QEMU 6.2.0 source plus hw/misc/pcie_ep_demo.c
  qemu-build/                   QEMU build directory
  qemu-dev/                     extracted glib/pixman/zlib development files
  driver/                       out-of-tree kernel module
  rootfs/                       initramfs staging tree
  scripts/                      helper scripts
  initramfs.cpio.gz             generated tiny guest image
  README.md
```

## 1. Build QEMU with the custom PCIe endpoint

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp

export PATH=/home/tharun/workspaces/install/eda-env/bin:/home/tharun/workspaces/install/ninja/bin:$PATH
export PKG_CONFIG=/home/tharun/workspaces/install/eda-env/bin/pkg-config.bin
export PKG_CONFIG_LIBDIR=/home/tharun/workspaces/install/qemu-dev/usr/lib/x86_64-linux-gnu/pkgconfig

mkdir -p qemu-build
cd qemu-build

../qemu-src/qemu-6.2.0/configure \
  --target-list=x86_64-softmmu \
  --enable-kvm \
  --disable-werror \
  --disable-docs \
  --disable-gtk \
  --disable-sdl \
  --disable-spice \
  --disable-libusb \
  --disable-gnutls \
  --disable-slirp

ninja -j4
```

Verify that the device exists:

```bash
./qemu-system-x86_64 -device help 2>/dev/null | grep pcie-ep-demo
```

## 2. Build the kernel driver

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp/driver
make
ls -lh pcie_ep_demo.ko
```

The module is built against the running host kernel, `/lib/modules/$(uname -r)/build`.

## 3. Build the tiny Linux guest

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp
./scripts/build_rootfs.sh
```

This stages busybox, the driver module, and a small `/init`, then creates `initramfs.cpio.gz`.

## 4. Run QEMU

Make the copied kernel readable first if needed:

```bash
chmod +r /home/tharun/workspaces/my_experiments/qemu_exp/vmlinuz/vmlinuz-6.8.0-138-generic
```

Then run:

```bash
cd /home/tharun/workspaces/my_experiments/qemu_exp

./qemu-build/qemu-system-x86_64 \
  -machine q35,accel=kvm \
  -cpu host \
  -m 512 \
  -nographic \
  -kernel /home/tharun/workspaces/my_experiments/qemu_exp/vmlinuz/vmlinuz-6.8.0-138-generic \
  -initrd initramfs.cpio.gz \
  -append "console=ttyS0,115200 earlyprintk=serial nokaslr module.sig_enforce=0 rdinit=/init" \
  -device pcie-root-port,id=rp0,chassis=1,slot=1 \
  -device pcie-ep-demo,bus=rp0
```

`module.sig_enforce=0` is used because the host kernel has module signing enabled but this
out-of-tree module is not signed with a trusted key.

## 5. Observe transactions

Inside the guest:

```sh
lspci -nn
dmesg | grep pcie_ep_demo
rmmod pcie_ep_demo
insmod /root/pcie_ep_demo.ko
cat /proc/interrupts | grep pcie
```

Expected `lspci` output includes:

```text
01:00.0 Unassigned class [ff00]: Device [1234:beef] (rev 10)
```

On the host terminal running QEMU, look for lines such as:

```text
[pcie-ep-demo] CONFIG READ ...
[pcie-ep-demo] MMIO WRITE ...
[pcie-ep-demo] MMIO READ ...
[pcie-ep-demo] DMA start ...
[pcie-ep-demo] DMA read from guest src done
[pcie-ep-demo] DMA write to guest dst done
```

The driver verifies a 256-byte DMA copy and prints `DMA verification: PASS`.

## 6. Learn by changing things

Device model:

- Edit `qemu-src/qemu-6.2.0/hw/misc/pcie_ep_demo.c`
- Rebuild QEMU with `ninja -j4`
- Rerun the VM

Driver:

- Edit `driver/pcie_ep_demo.c`
- Rebuild with `make`
- Copy `driver/pcie_ep_demo.ko` to `rootfs/root/pcie_ep_demo.ko`
- Rebuild the initramfs with `./scripts/build_rootfs.sh`
- Rerun the VM

## Key files

- `qemu-src/qemu-6.2.0/hw/misc/pcie_ep_demo.c`: PCIe endpoint model
- `driver/pcie_ep_demo.c`: Linux PCI driver
- `rootfs/init`: tiny guest init
- `scripts/build_rootfs.sh`: initramfs builder
- `scripts/run_qemu.sh`: example launch command
EOF
echo done