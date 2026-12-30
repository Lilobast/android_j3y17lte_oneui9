#!/sbin/sh
# TWRP installer of the optional KernelSU-Next boot image for One UI 9 (Galaxy J3 2017). Writes only BOOT. Back to normal: flash the ROM zip again.
OUT=/proc/self/fd/$2; ZIP="$3"; BN=/dev/block/platform/13540000.dwmmc0/by-name
ui(){ echo "ui_print $1" >> $OUT; echo "ui_print" >> $OUT; }
die(){ ui " "; ui "STOPPED: $1"; ui "$2"; exit 1; }
NOTHING="Nothing was written."; BOOT_SIZE=@BOOT_SIZE@; BOOT_SHA=@BOOT_SHA@; SYS_SIZE=@SYS_SIZE@; SYS_HEAD=@SYS_HEAD@
ui "KernelSU-Next boot image for One UI 9 TEST"; ui "Optional. Use this or Magisk, not both."
[ "$(getprop ro.product.device)" = j3y17lte ] || die "this phone is not a j3y17lte." "$NOTHING"
for p in SYSTEM BOOT; do [ -b $BN/$p ] || die "partition $p not found." "$NOTHING"; done
# the first 4 KB hold the unique number of the system image: this kernel belongs to exactly one ROM build
[ "$(dd if=$BN/SYSTEM bs=4096 count=1 2>/dev/null | sha256sum | cut -d' ' -f1)" = $SYS_HEAD ] || die "it belongs to another ROM build (@ROM@)." "$NOTHING"
[ "$(cat /sys/class/block/$(basename $(readlink -f $BN/BOOT))/size)" -ge $((($BOOT_SIZE+511)/512)) ] || die "BOOT is too small." "$NOTHING"
[ "$(unzip -p "$ZIP" boot.img | sha256sum | cut -d' ' -f1)" = $BOOT_SHA ] || die "the zip is damaged, copy it again." "$NOTHING"
ui "Writing BOOT..."; unzip -p "$ZIP" boot.img | dd of=$BN/BOOT bs=1048576 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches
[ "$(dd if=$BN/BOOT bs=1048576 2>/dev/null | head -c $BOOT_SIZE | sha256sum | cut -d' ' -f1)" = $BOOT_SHA ] || die "BOOT was not written correctly." "Stay in TWRP and flash the ROM zip again."
ui "Done. Now install the KernelSU-Next app in Android."; ui "To go back, flash the ROM zip again."
exit 0
