#!/bin/bash
# Emulator-only build of our 4.19 (QEMU "virt" board, Cortex-A53) from a copy in ~/oneui9/ekernel. Never for the phone.
set -e
S=~/los24-kernel/exynos7570-4.19; K=~/oneui9/ekernel; O=~/oneui9/eout
C=~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin; export PATH=$C:$PATH
[ -d $K ] || { mkdir -p $K; tar -C $S --exclude=.git -cf - . | tar -C $K -xf -; }
mkdir -p $O; cp ~/los24-kernel/out/j3-panfrost/.config $O/.config
cd $K; chmod +x scripts/config
cf(){ scripts/config --file $O/.config "$@"; }
grep -lE "^config ARCH_(EXYNOS|VEXPRESS)" -r arch/arm64/Kconfig.platforms
cf -d ARCH_EXYNOS -d ARCH_EXYNOS7570 -e ARCH_VEXPRESS -e SERIAL_AMBA_PL011 -e SERIAL_AMBA_PL011_CONSOLE -e VIRTIO_MMIO -e VIRTIO_BLK -e VIRTIO_NET -e PCI -e PCI_HOST_GENERIC -e VIRTIO_PCI -e HW_RANDOM_VIRTIO -e ARM_PSCI -e PSTORE -e DEVTMPFS \
 --set-str CMDLINE "androidboot.hardware=samsungexynos7570 androidboot.console=ttyAMA0 androidboot.selinux=permissive j3_permissive=1 androidboot.boot_devices=13540000.dwmmc0 printk.devkmsg=on panic=5 loglevel=7" 
for i in 1 2 3; do
for c in $(grep -oE "^CONFIG_[A-Z0-9_]*(EXYNOS|SAMSUNG|SEC_|SCSC|S2MPU|S2M|S3C|S5P|BATTERY|CHARGER|FUELGAUGE|MUIC|CCIC|J3|ISL98611|KTD|MALI|PANFROST|DWC3|MMC_DW|_TZ|FMP)[A-Z0-9_]*=[ym]" $O/.config | sed 's/CONFIG_//;s/=.*//'); do echo "-d $c"; done | xargs -r scripts/config --file $O/.config
make ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu- O=$O olddefconfig >/dev/null; done
# the virtio disk gets the phone's eMMC name, so the phone's own fstab works unchanged
grep -q oneui9 drivers/of/platform.c || sed -i '/^static void of_device_make_bus_id/,/^}/s#^\t/\* Construct the name#\tif (!strcmp(node->full_name, "virtio_mmio@a003e00")) { dev_set_name(dev, "13540000.dwmmc0"); return; } /* oneui9 emulator */\n&#' drivers/of/platform.c
cf -d SOFTLOCKUP_DETECTOR -d HARDLOCKUP_DETECTOR -d DEBUG_SNAPSHOT -d DBG_SNAPSHOT -d CORESIGHT
sed -i "/battery\//d" drivers/Makefile
# virtual USB port with the phone's controller name
sed -i 's/^static const char *gadget_name = "dummy_udc";/static const char gadget_name[] = "13600000.dwc3";/; s/\\(gadget_name\\)\\[\\] = "dummy_udc"/\\1[] = "13600000.dwc3"/; s/platform_device_alloc(gadget_name, i)/platform_device_alloc(gadget_name, -1)/' drivers/usb/gadget/udc/dummy_hcd.c
A="ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu- O=$O"
cf -e BLK_DEV_INITRD -e SERIAL_AMBA_PL011_CONSOLE -e VIRTIO_MMIO -e VIRTIO_BLK -e VIRTIO_NET -e E1000 -d DRM_VIRTIO_GPU -e DRM_VKMS -d TYPEC -d USB_NOTIFY_LAYER -d USB_NOTIFIER -d USB_HOST_NOTIFY -d PDIC_SLSI_NON_MCU -d PDIC_PD30 -d USB_TYPEC_MANAGER_NOTIFIER -d PDIC_NOTIFIER -d INPUT_BOOSTER -d KEYBOARD_GPIO -e ION -e ION_EXYNOS -e ION_SYSTEM_HEAP -e ION_CMA_HEAP -d ION_HPA_HEAP -d ION_CARVEOUT_HEAP -d ION_TEST -d ION_DEBUG_EVENT_RECORD -e USB_SUPPORT -e USB -e USB_GADGET -e USB_DUMMY_HCD -e USB_ACM -d USB_CONFIGFS_F_SS_MON_GADGET
make $A olddefconfig >/dev/null; grep -cE "=y" $O/.config; grep -E "EXYNOS|SAMSUNG|SEC_|SCSC" $O/.config | grep =y | tr '\n' ' '
make $A KCFLAGS=-Wno-error -k -j14 Image > $O/build.log 2>&1; echo rc=$?; ls -la $O/arch/arm64/boot/Image
