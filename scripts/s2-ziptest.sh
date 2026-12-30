#!/bin/bash
# s2-ziptest.sh <zip> <system MiB> <case> [seconds]: runs the zip in the emulator with the real TWRP files
# cases: good, wrongdev, olddata, owndata, damaged, mounted
W=~/oneui9; T=$W/zt-$(basename $1 | grep -oE "test[0-9]+")-$3; Q=~/los24/prebuilts/android-emulator/trusty-x86_64; Z=$1; rm -rf $T; mkdir -p $T; cd $T; cp -a $W/scr/tw/r r
[ $3 = damaged ] && { cp $Z z.zip; printf 'XXXX' | dd of=z.zip bs=1 seek=$(( $(stat -c %s z.zip)/2 )) conv=notrunc status=none; Z=$T/z.zip; }
DEV=j3y17lte; [ $3 = wrongdev ] && DEV=coreprimeve3g
rm -f r/init r/sbin/getprop; printf '#!/sbin/sh\n[ "$1" = ro.product.device ] && echo %s\n' $DEV > r/sbin/getprop
C=$(ls -d ~/los24/prebuilts/clang/host/linux-x86/clang-*/bin/clang | tail -1)
$C --target=aarch64-linux-gnu -O1 -nostdlib -static -fuse-ld=lld -Wl,-e,_start -o r/init /mnt/e/Home/AI/LOS_J3/oneui9/src/ztinit.c
cat > r/init.sh <<I
#!/sbin/sh
export PATH=/sbin:/system/bin LD_LIBRARY_PATH=/sbin
busybox mount -t sysfs sys /sys; busybox mount -t tmpfs tmp /tmp
B=/dev/block/platform/13540000.dwmmc0/by-name; busybox mkdir -p \$B; busybox ln -s /proc/self/fd /dev/fd
for p in /sys/class/block/*; do n=\$(busybox sed -n 's/^PARTNAME=//p' \$p/uevent); [ -n "\$n" ] && busybox ln -s /dev/\$(busybox basename \$p) \$B/\$n; done
Z=; for d in /sys/class/block/vd?; do [ -e \$d/\$(busybox basename \$d)1 ] || Z=/dev/\$(busybox basename \$d); done
[ $3 = olddata ] && { busybox mount -t ext4 \$B/USERDATA /data; busybox mkdir -p /data/system; busybox umount /data; }
[ $3 = owndata ] && { busybox mount -t ext4 \$B/USERDATA /data; busybox mkdir -p /data/system/package_cache; printf "ABX\\0\\001org.j3.oneui9.screen\\0" > /data/system/packages.xml; busybox umount /data; }
[ $3 = mounted ] && { busybox mount -t ext4 \$B/SYSTEM /system; busybox grep SYSTEM /proc/mounts; busybox grep /system /proc/mounts; }
sum(){ for n in SYSTEM BOOT EFS CPEFS PARAM RECOVERY; do echo "ZT \$1 \$n \$(busybox dd if=\$B/\$n bs=1048576 count=3 2>/dev/null | busybox sha256sum | busybox cut -c1-16)"; done; }
busybox mkdir /tmp/sd; busybox mount -t ext4 -o ro \$Z /tmp/sd; Z=/tmp/sd/oneui9.zip
sum before; busybox unzip -p \$Z META-INF/com/google/android/update-binary > /tmp/ub; busybox chmod 755 /tmp/ub; exec 5>/tmp/ui
/tmp/ub 3 5 \$Z; echo "ZT exit \$?"; busybox sed 's/^/ZT /' /tmp/ui; sum after; echo ZTEND; busybox sync; echo o > /proc/sysrq-trigger; busybox sleep 60
I
chmod 755 r/init r/init.sh r/sbin/getprop; (cd r; find . | cpio -o -H newc --quiet | gzip -1) > rd
mkdir sd; ln $Z sd/oneui9.zip 2>/dev/null || cp $Z sd/oneui9.zip; truncate -s $(( $(stat -c %s $Z)/1048576 + 120 ))M sd.img; mkfs.ext4 -q -O ^metadata_csum -d sd sd.img; rm -r sd
truncate -s $(( $2 + 260 ))M d.img; sgdisk -o -n1:2048:+20M -c1:EFS -n2:0:+20M -c2:CPEFS -n3:0:+$2M -c3:SYSTEM -n4:0:+32M -c4:BOOT -n5:0:+100M -c5:USERDATA -n6:0:+20M -c6:PARAM -n7:0:+20M -c7:RECOVERY d.img >/dev/null
st(){ sgdisk -i$1 d.img | awk '/First sector/{print $3}'; }
for p in 1:20 2:20 5:100 3:$2; do n=${p%%:*}; rm -f p.img; truncate -s ${p#*:}M p.img; mkfs.ext4 -q -O ^metadata_csum p.img; dd if=p.img of=d.img bs=1M seek=$(( $(st $n)/2048 )) conv=notrunc,sparse status=none; done; rm p.img
timeout ${4:-60} $Q/bin/qemu-system-aarch64 -L $Q/share/qemu -M virt,gic-version=2 -cpu cortex-a53 -smp 2 -m 1800 -accel tcg,thread=multi -nographic -no-reboot -monitor none -kernel $W/eout/arch/arm64/boot/Image -initrd rd -append "rdinit=/init androidboot.oneui9emu=1" \
 -drive if=none,id=d,file=d.img,format=raw,cache=unsafe -device virtio-blk-device,drive=d -drive if=none,id=z,file=sd.img,format=raw,readonly=on -device virtio-blk-device,drive=z -serial stdio < /dev/null > log 2>&1
tr -d '\r' < log | grep -E "^ZT" > res; echo "== $3"; cat res; [ -s res ] || tail -15 log | cut -c1-150
