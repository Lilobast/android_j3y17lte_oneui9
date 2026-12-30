#!/bin/bash
# s2-ksu.sh <name in ~/oneui9/scr, e.g. t30b>: KernelSU-Next boot image that belongs to that ROM build + TWRP zip. Kernel: kernel-ksu.sh
set -e; N=$1; W=~/oneui9; S=/mnt/e/Home/AI/LOS_J3/oneui9; Z=oneui9-j3y17lte-$N-kernelsu-next.zip; B=$W/scr/$N-ksu-boot.img
bash $S/scripts/bootvar.sh $W/scr/$N-boot.img $W/ksu/out/Image-on - - $B | tail -3
b=$(stat -c %s $B); [ $b -le 33554432 ]; T=$(mktemp -d $W/zipXXXX); trap 'rm -rf $T' EXIT; mkdir -p $T/META-INF/com/google/android; cp $B $T/boot.img
sed "s/@BOOT_SIZE@/$b/;s/@BOOT_SHA@/$(sha256sum < $B | cut -c1-64)/;s/@SYS_SIZE@/$(stat -c %s $W/scr/$N.img)/;s/@SYS_HEAD@/$(head -c 4096 $W/scr/$N.img | sha256sum | cut -c1-64)/;s/@ROM@/$N/" $S/scripts/zip-ksu-binary.sh | tr -d '\r' > $T/META-INF/com/google/android/update-binary
! grep -q '@[A-Z_]*@' $T/META-INF/com/google/android/update-binary; chmod 755 $T/META-INF/com/google/android/update-binary; echo "# see update-binary" > $T/META-INF/com/google/android/updater-script
rm -f $W/zipout/$Z; cd $T; zip -q -X -6 $W/zipout/$Z META-INF/com/google/android/update-binary META-INF/com/google/android/updater-script boot.img; cp $W/zipout/$Z $S/out/
cd $W/zipout; h=$(sha256sum $Z); [ "$(sha256sum < $S/out/$Z | cut -c1-64)" = "${h%% *}" ]; { grep -v " .*$Z" $S/out/SHA256SUMS || true; echo "$h"; } > $W/scr/ssk; cp $W/scr/ssk $S/out/SHA256SUMS; ls -la $S/out/$Z; echo KSUZIPOK
