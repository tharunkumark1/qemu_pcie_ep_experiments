export PATH := /home/tharun/workspaces/my_experiments/qemu_exp/arm64/toolchain/usr/bin:/usr/bin:/bin
export LD_LIBRARY_PATH := /home/tharun/workspaces/my_experiments/qemu_exp/arm64/toolchain/usr/lib/x86_64-linux-gnu
export ARCH := arm64
export CROSS_COMPILE := aarch64-linux-gnu-

KDIR := /home/tharun/workspaces/my_experiments/qemu_exp/arm64/kernel-headers-generic/usr/src/linux-headers-5.15.0-202-generic

obj-m += pcie_ep_demo.o

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
