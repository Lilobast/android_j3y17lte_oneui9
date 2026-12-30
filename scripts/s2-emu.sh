#!/bin/bash
# s2-emu.sh <seconds> [commands file typed into the console shell]: boots the image on an emulated Cortex-A53 with 1800 MB RAM
W=~/oneui9; B=$W/build; Q=~/los24/prebuilts/android-emulator/trusty-x86_64; L=$B/emu.log; T=$1; C=$2
rm -f $L $B/con; mkfifo $B/con; exec 3<>$B/con
timeout $T $Q/bin/qemu-system-aarch64 -L $Q/share/qemu -M virt,gic-version=2 -cpu cortex-a53 -smp 4 -m 1800 -accel tcg,thread=multi,tb-size=1024 -nographic -no-reboot -monitor none \
 -kernel $W/eout/arch/arm64/boot/Image -initrd $B/ramdisk-oneui9 -append "androidboot.oneui9emu=1 $EXTRA" \
 -drive if=none,id=d,file=$B/disk.img,format=raw,cache=unsafe -device virtio-blk-device,drive=d,bus=virtio-mmio-bus.31 \
 -netdev user,id=n -device virtio-net-device,netdev=n -serial stdio <&3 > $L 2>&1 &
P=$!; [ -n "$C" ] && while read -r s c; do for i in $(seq $s); do kill -0 $P 2>/dev/null || break 2; sleep 1; done; printf '%s\n' "$c" >&3; done < $C
wait $P; echo "qemu rc=$?"; tr -d '\r' < $L > $B/emu.txt; wc -l $B/emu.txt
