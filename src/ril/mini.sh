#!/bin/bash
# mini.sh <kernel Image>: small emulator test (~1-2 min): fake disk (EFS, CPEFS, RADIO, USERDATA), the private 32-bit root and mini-init.sh
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; W=~/oneui9/agents/ril; M=$W/mini; K=${1:-$W/eo/arch/arm64/boot/Image}; mkdir -p $M; cd $M
rm -rf efs cpefs rd disk.img rd.gz; mkdir -p efs/imei efs/FactoryApp cpefs/nv rd
head -c 1048576 /dev/zero > efs/nv_data.bin; echo test > efs/nv_data.bin.md5; printf 'sim_count: 1\n' > efs/factory.prop; echo XEF > efs/imei/mps_code.dat; echo fake > cpefs/nv/fake
truncate -s 20M e.img c.img; mkfs.ext4 -q -F -d efs e.img; mkfs.ext4 -q -F -d cpefs c.img
truncate -s 160M disk.img; sgdisk -o -n1:2048:+20M -c1:EFS -n2:0:+20M -c2:CPEFS -n3:0:+40M -c3:RADIO -n4:0:+64M -c4:USERDATA disk.img > /dev/null
s(){ sgdisk -i$1 disk.img | sed -n 's/^First sector: \([0-9]*\).*/\1/p'; }
dd if=e.img of=disk.img bs=512 seek=$(s 1) conv=notrunc status=none; dd if=c.img of=disk.img bs=512 seek=$(s 2) conv=notrunc status=none; rm e.img c.img
sums(){ for n in 1 2; do dd if=disk.img bs=512 skip=$(s $n) count=40960 status=none | sha256sum | cut -c1-16; done | tr '\n' ' '; }; before=$(sums)
mkdir -p rd/{bin,proc,sys,dev,tmp,mnt2,vendor}; cp -a $W/ril32 rd/vendor/ril32; cp $W/j3ril rd/bin/; ln -s vendor/ril32/system rd/system; ln -s ril32/vendor/bin rd/vendor/bin; ln -s ril32/vendor/lib rd/vendor/lib
cp $P/mini-init.sh rd/init.sh; $(ls -d ~/los24/prebuilts/clang/host/linux-x86/clang-*/bin/clang | tail -1) --target=aarch64-linux-gnu -O1 -nostdlib -static -fuse-ld=lld -Wl,-e,_start -o rd/init $P/mini-first.c; chmod 755 rd/init.sh rd/init rd/bin/j3ril; (cd rd; find . | cpio -o -H newc -R 0:0 2>/dev/null) | gzip -1 > rd.gz
# Android 11's libc aborts without /dev/urandom, even in the "mount" that would create it: add the nodes to the ramdisk
G=$(ls ~/oneui9/kernel/out*/usr/gen_init_cpio | head -1); printf 'nod /dev/urandom 0444 0 0 c 1 9\nnod /dev/random 0444 0 0 c 1 8\nnod /dev/null 0666 0 0 c 1 3\nnod /dev/console 0600 0 0 c 5 1\n' > nodes; $G nodes | gzip -1 >> rd.gz
Q=~/oneui9/emupack/q; nice -n 10 timeout ${T:-400} $Q/bin/qemu-system-aarch64 -L $Q/share/qemu -M virt,gic-version=2 -cpu cortex-a53 -smp 4 -m 1500 -accel tcg,thread=multi -nographic -no-reboot -monitor none -kernel $K -initrd rd.gz -append "rdinit=/init j3_modem=1 loglevel=5" -drive if=none,id=d,file=disk.img,format=raw,cache=unsafe -device virtio-blk-device,drive=d -serial stdio < /dev/null > log 2>&1 || true
tr -d '\r' < log | grep -a "^MT" ; after=$(sums); echo "host: before $before after $after"; [ "$before" = "$after" ] && echo "host: EFS and CPEFS areas identical" || echo "host: CHANGED"
