#!/bin/bash
# osinfo-check.sh <system.img> <mount dir>: the start of the image mounts as cramfs and has what TWRP and Magisk's installer read; EROFS behind it untouched
set -e; T=$(mktemp -d); trap 'sudo umount $T/m 2>/dev/null; rm -rf $T' EXIT; mkdir $T/m
{ head -c 1024 "$1"; head -c 3072 /dev/zero; } > $T/i; sudo mount -t cramfs -o loop,ro $T/i $T/m
for f in $T/m/build.prop $T/m/system/build.prop; do grep -qx 'ro.build.version.sdk=37' $f; grep -qx 'ro.product.cpu.abi=arm64-v8a' $f; done
[ "$(readlink $T/m/init)" = /system/bin/init ]; [ -d $T/m/system/bin ]
[ "$(head -c 1028 "$1" | tail -c 4 | xxd -p)" = e2e1f5e0 ]
