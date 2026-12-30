#!/bin/bash
# copies the logs written inside the emulated phone to ~/oneui9/logs and checks that EFS/CPEFS were not changed
W=~/oneui9; B=$W/build; D=$B/disk.img; st(){ sgdisk -i$1 $D | awk '/First sector/{print $3}'; }
for n in 1 2; do dd if=$D bs=1M skip=$(( $(st $n)/2048 )) count=20 status=none | sha256sum; done | cmp - $B/efs.sha && echo "EFS and CPEFS unchanged"
mkdir -p $W/mnt/d $W/logs; cp --sparse=always $D $B/snap.img; sudo mount -o loop,offset=$(( $(st 5)*512 )) $B/snap.img $W/mnt/d && { sudo cp -r $W/mnt/d/local/tmp/. $W/logs/; sudo rm -rf $W/logs/tombstones; sudo cp -r $W/mnt/d/tombstones $W/logs/; sudo chown -R bast: $W/logs; sudo umount $W/mnt/d; }; rm -f $B/snap.img; ls -la $W/logs $W/logs/tombstones | head -30
