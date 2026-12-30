#!/bin/bash
# keeps the emulator's data partition (unpacked APEX files) for the next run
W=~/oneui9; D=$W/build/disk.img; dd if=$D of=$W/data.img bs=1M skip=$(( $(sgdisk -i5 $D | awk '/First sector/{print $3}')/2048 )) count=5000 conv=sparse status=none; e2fsck -fy $W/data.img | tail -1
