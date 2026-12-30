#!/bin/bash
# Disk for the emulator: GPT with the phone's partition names; EFS/CPEFS are empty fakes used to check nothing writes to them
set -e
W=~/oneui9; B=$W/build; D=$B/disk.img; [ -f $W/data.img ] && KEEP=1; rm -f $D; truncate -s 9G $D
sgdisk -o -n1:2048:+20M -c1:EFS -n2:0:+20M -c2:CPEFS -n3:0:+2656M -c3:SYSTEM -n4:0:+200M -c4:CACHE -n5:0:+5000M -c5:USERDATA -n6:0:+4M -c6:PERSISTENT -n7:0:+4M -c7:STEADY -n8:0:+8M -c8:PARAM $D >/dev/null
st(){ sgdisk -i$1 $D | awk '/First sector/{print $3}'; }
for p in 1:20M 2:20M 4:200M 5:5000M; do n=${p%%:*}; rm -f $B/p.img; truncate -s ${p#*:} $B/p.img; mkfs.ext4 -q -O ^metadata_csum $B/p.img; [ $n = 4 ] && debugfs -w -R "write /mnt/e/Home/AI/LOS_J3/oneui9/scripts/emu.sh emu.sh" $B/p.img 2>/dev/null; [ $n = 5 -a -n "$KEEP" ] && cp --sparse=always $W/data.img $B/p.img; dd if=$B/p.img of=$D bs=1M seek=$(( $(st $n)/2048 )) conv=notrunc,sparse status=none; done; rm $B/p.img
dd if=$B/system.img of=$D bs=1M seek=$(( $(st 3)/2048 )) conv=notrunc,sparse status=none
for n in 1 2; do dd if=$D bs=1M skip=$(( $(st $n)/2048 )) count=20 status=none | sha256sum; done > $B/efs.sha; sgdisk -p $D | tail -9; cat $B/efs.sha
