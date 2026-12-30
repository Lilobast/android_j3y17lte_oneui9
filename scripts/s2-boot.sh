#!/bin/bash
# Ramdisk (our LOS 24 first stage + new fstab + logo program) and the phone boot image (LOS 24 kernel, K=pf83 unless given, only its built-in command line changes)
# NOLOGO=1: without the logo program. OUT=<dir>: write elsewhere.
set -e -o pipefail
K=${K:-pf83}; W=~/oneui9; B=$W/build; O=${OUT:-$B}; S=/mnt/e/Home/AI/LOS_J3; T=$S/scripts/tools/samsung_bootimg.py; L=$S/oneui9/agents/bootlogo/ready; sudo rm -rf $O/boot $O/rd
python3 -I $T unpack $S/los24/out/boot-$K-los24.img $O/boot >/dev/null; mkdir $O/rd; (cd $O/rd; (gzip -dc ../boot/ramdisk 2>/dev/null || lz4 -dc ../boot/ramdisk) | sudo cpio -idm --quiet; ls -la . dev; sudo cp $B/fstab fstab.samsungexynos7570; sudo chmod 755 fstab.samsungexynos7570
 # logo: our program is /init, draws in a child and at once starts the real one
 [ -n "$NOLOGO" ] || { bash $L/s2-logo.sh $S/oneui9/logs-phone/run6/q-720-1560-1.raw $O/oneui9-logo; sudo mv init init.real; sudo install -m 750 -o root -g root $O/oneui9-logo init; }
 sudo find . | LC_ALL=C sort | sudo cpio -o -H newc -R 0:0 --quiet | gzip -9n > ../ramdisk-oneui9)
# device tree: from pf80 on LineageOS 24 has a hardware watchdog and the modem in it, see s2-dtb.py. DT=mem: with the modem's 92 MB (needs IMAGE=<kernel with j3-modemram>)
[ -z "$DTB" ] || { python3 -I $S/los24/scripts/tools/dtbh.py unpack $O/boot/dt $O/boot/x > /dev/null; [ "$(ls $O/boot/x/*.dtb | wc -l)" = 1 ]; cp $DTB $O/boot/x/entry_0.dtb; python3 -I $S/los24/scripts/tools/dtbh.py pack $O/boot/x $O/boot/dt > /dev/null; rm -r $O/boot/x; } # DTB=<file>: another device tree
[ $K = pf71 ] || [ $K = pf74 ] || { python3 -I $S/oneui9/scripts/s2-dtb.py $O/boot/dt $O/boot/dt.new $DT; mv $O/boot/dt.new $O/boot/dt; }
[ -z "$IMAGE" ] || cp $IMAGE $O/boot/kernel
python3 -I - $O/boot/kernel <<'P'
import sys
p=sys.argv[1]; b=open(p,'rb').read()
# fbcon=map:1: the kernel's text console waits for a screen fb1 that never comes, so it never clears or draws on fb0 (no cursor either)
a=b'j3_timeout=0 vt.global_cursor_default=0 '; n=b'j3_timeout=900 fbcon=map:1 '.ljust(len(a)); assert b.count(a)==1; b=b.replace(a,n); open(p,'wb').write(b); i=b.find(n); print(b[i-200:i+260].split(b'\0')[0].decode())
P
python3 -I $T repack $O/boot $O/boot-oneui9.img $O/ramdisk-oneui9; ls -la $O/boot-oneui9.img
