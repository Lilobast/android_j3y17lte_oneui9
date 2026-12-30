#!/sbin/sh
# TWRP installer of the One UI 9 test image (Galaxy J3 2017, j3y17lte). Writes SYSTEM and BOOT; of the data of an earlier test image only the app list cache is dropped.
OUT=/proc/self/fd/$2; ZIP="$3"; BN=/dev/block/platform/13540000.dwmmc0/by-name; MNT=/data
ui(){ echo "ui_print $1" >> $OUT; echo "ui_print" >> $OUT; }
die(){ ui " "; ui "STOPPED: $1"; ui "$2"; exit 1; }
NOTHING="Nothing was written."
SYS_SIZE=@SYS_SIZE@; SYS_SHA=@SYS_SHA@; BOOT_SIZE=@BOOT_SIZE@; BOOT_SHA=@BOOT_SHA@
# in 512-byte sectors: TWRP's 32-bit shell can't compare numbers above 2 GB
sectors(){ cat /sys/class/block/$(basename $(readlink -f $1))/size; }
sha_zip(){ unzip -p "$ZIP" $1 | sha256sum | cut -d' ' -f1; }
# exactly $2 bytes of block device $1, read from the flash and not from the cache
sha_dev(){ sync; echo 3 > /proc/sys/vm/drop_caches; { dd if=$1 bs=1048576 count=$(($2/1048576)); dd if=$1 bs=4096 skip=$(($2/1048576*256)) count=$((($2%1048576+4095)/4096)) | head -c $(($2%1048576)); } 2>/dev/null | sha256sum | cut -d' ' -f1; }

ui "One UI 9 TEST image for the Galaxy J3 2017"
ui "Not for daily use: calls, mobile data and GPS are not proven yet."
[ "$(getprop ro.product.device)" = j3y17lte ] || die "this phone is not a j3y17lte." "$NOTHING"
for p in SYSTEM BOOT; do [ -b $BN/$p ] || die "partition $p not found." "$NOTHING"; done
[ "$(sectors $BN/SYSTEM)" -ge $((($SYS_SIZE+511)/512)) ] || die "SYSTEM is too small." "$NOTHING"
[ "$(sectors $BN/BOOT)" -ge $((($BOOT_SIZE+511)/512)) ] || die "BOOT is too small." "$NOTHING"
b=$(cat /sys/class/power_supply/battery/capacity 2>/dev/null); [ -n "$b" ] && [ "$b" -lt 40 ] && die "battery at $b %, charge it to 40 % first." "$NOTHING"
grep -q " $MNT " /proc/mounts || mount -t ext4 $BN/USERDATA $MNT 2>/dev/null
grep -q " $MNT " /proc/mounts || die "can't read the data partition. Use Wipe > Format Data first." "$NOTHING"
own(){ grep -q org.j3.oneui9.screen $MNT/system/packages.xml 2>/dev/null; } # data of an earlier One UI 9 test image may stay
[ -e $MNT/system ] && ! own && die "data of another system found. Back it up, then use Wipe > Format Data." "$NOTHING"
for d in $(grep "^$(readlink -f $BN/SYSTEM) " /proc/mounts | cut -d' ' -f2) $(grep "^$BN/SYSTEM " /proc/mounts | cut -d' ' -f2); do umount $d; done
grep -qE "^($(readlink -f $BN/SYSTEM)|$BN/SYSTEM) " /proc/mounts && die "SYSTEM is in use. Unmount it in TWRP." "$NOTHING"

ui "1/5 Checking the zip..."
[ "$(sha_zip system.img)" = $SYS_SHA ] && [ "$(sha_zip boot.img)" = $BOOT_SHA ] || die "the zip is damaged, copy it again." "$NOTHING"
ui "2/5 Writing SYSTEM..."
unzip -p "$ZIP" system.img | dd of=$BN/SYSTEM bs=1048576 2>/dev/null
ui "3/5 Checking SYSTEM..."
[ "$(sha_dev $BN/SYSTEM $SYS_SIZE)" = $SYS_SHA ] || die "SYSTEM was not written correctly." "BOOT is unchanged. Restore your SYSTEM backup, or try again."
ui "4/5 Writing BOOT..."
unzip -p "$ZIP" boot.img | dd of=$BN/BOOT bs=1048576 2>/dev/null
ui "5/5 Checking BOOT..."
[ "$(sha_dev $BN/BOOT $BOOT_SIZE)" = $BOOT_SHA ] || die "BOOT was not written correctly." "Stay in TWRP and restore your BOOT backup."
own && rm -rf $MNT/system/package_cache && ui "Kept your data."
ui " "; ui "Done. SYSTEM and BOOT are written and checked."
ui "@END@"
exit 0
