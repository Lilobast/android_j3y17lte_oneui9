#!/bin/bash
# s2-zip.sh <system.img> <boot.img> <out.zip>: TWRP zip (lightly compressed: TWRP on this phone cannot open zips over 2 GiB, found with test17)
set -e; S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; W=$(mktemp -d ~/oneui9/zipXXXX); trap 'rm -rf $W' EXIT; O=$(realpath -m $3)
mkdir -p $W/META-INF/com/google/android; ln $1 $W/system.img 2>/dev/null || cp $1 $W/system.img; ln $2 $W/boot.img 2>/dev/null || cp $2 $W/boot.img
h(){ sha256sum $1 | cut -d' ' -f1; }
E="The phone returns to TWRP by itself after 15 minutes."; [ -z "$TESTER" ] || E="First start: about 5 minutes. If it is not up after 15 minutes, it returns to TWRP. Test build with higher speeds: CPU up to 1690 MHz, memory 830 MHz."
sed "s/@END@/$E/; s/@SYS_SIZE@/$(stat -c %s $1)/; s/@SYS_SHA@/$(h $1)/; s/@BOOT_SIZE@/$(stat -c %s $2)/; s/@BOOT_SHA@/$(h $2)/" $S/zip-update-binary.sh | tr -d '\r' > $W/META-INF/com/google/android/update-binary
grep -q '@[A-Z_]*@' $W/META-INF/com/google/android/update-binary && { echo "placeholder left"; exit 1; }
chmod 755 $W/META-INF/com/google/android/update-binary; echo "# see update-binary" > $W/META-INF/com/google/android/updater-script
# -4 is enough without Google; with it only the strongest level stays below the limit
rm -f $O; cd $W; zip -q -X -$([ -n "$GMS" ] && echo 9 || echo 4) $O META-INF/com/google/android/update-binary META-INF/com/google/android/updater-script boot.img system.img; ls -la $O
[ $(stat -c %s $O) -lt 2147000000 ] || { echo "ZIP TOO BIG for TWRP: $(stat -c %s $O) bytes, limit 2147483647"; exit 1; }
