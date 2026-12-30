#!/bin/bash
W=~/oneui9; cd $W/build; rm -f system.img
timeout ${MKT:-280} ${MKN:-} ~/los24/out/host/linux-x86/bin/mkfs.erofs -zlz4hc -C4096 -T 1794196015 --mount-point / --fs-config-file fscfg --file-contexts fc system.img root > mk.log 2>&1; echo mkfs rc=$?; tail -3 mk.log
echo "$(( $(stat -c %s system.img)>>20 )) MiB of 2656"; ~/los24/out/host/linux-x86/bin/dump.erofs -s system.img | grep -E "features|blocks"
# TWRP and Magisk's zip can't read EROFS: small read-only file system with the version lines in the free first 1024 bytes
python3 -I $(dirname "$(readlink -f "$0")")/../src/twrp/osinfo.py system.img root/system/build.prop write || { rm -f system.img; echo "FAIL: OS info for TWRP"; exit 1; }
