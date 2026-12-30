#!/bin/bash
# s2-pin.sh <tested system.img> <its boot image>: keep the LineageOS 24 vendor text files of a tested image in ~/oneui9/pin; s2-patch.sh puts them back
set -e; W=~/oneui9; M=$W/m7; rm -rf "${W:?}/pin"; mkdir -p $M $W/pin/vendor/etc/selinux; sudo mount -o loop,ro $1 $M
for f in build.prop etc/fstab.samsungexynos7570 etc/libnfc-nci.conf etc/libnfc-sec-vendor.conf etc/selinux/vendor_file_contexts; do sudo cat $M/system/vendor/$f > $W/pin/vendor/$f; done
sudo umount $M; rmdir $M; T=$(mktemp -d); python3 -I /mnt/e/Home/AI/LOS_J3/scripts/tools/samsung_bootimg.py unpack $2 $T/b >/dev/null
(gzip -dc $T/b/ramdisk 2>/dev/null || lz4 -dc $T/b/ramdisk) | (cd $T; cpio -i --quiet --to-stdout fstab.samsungexynos7570) > $W/pin/fstab; rm -rf "${T:?}"; find $W/pin -type f -size +0 | wc -l; cat $W/pin/fstab
