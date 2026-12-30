#!/system/bin/sh
# One UI 9 test image: block writes to every partition except USERDATA and CACHE (EFS, CPEFS, PARAM, BOOT... stay untouched)
B=/dev/block/platform/13540000.dwmmc0/by-name
for p in $B/*; do case ${p##*/} in USERDATA|CACHE) ;; *) blockdev --setro $p;; esac; done
for d in mmcblk0 mmcblk0boot0 mmcblk0boot1 mmcblk0rpmb; do [ -b /dev/block/$d ] && blockdev --setro /dev/block/$d; done
echo "oneui9: roguard EFS=$(blockdev --getro $B/EFS) CPEFS=$(blockdev --getro $B/CPEFS) DATA=$(blockdev --getro $B/USERDATA)" > /dev/kmsg
setprop vendor.oneui9.roguard 1
