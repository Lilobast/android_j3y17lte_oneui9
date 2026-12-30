# mkall.sh: test boot images for One UI 9: pf71+SD, pf74 (HS200 storage, touch by interrupt), pf74+SD. UNTESTED, one at a time, after the user's OK.
set -e; S=/mnt/e/Home/AI/LOS_J3/oneui9; O=~/oneui9/scr/boots; mkdir -p $O/pf74; X=$S/out/boot-tests; mkdir -p $X
K=pf74 OUT=$O/pf74 bash $S/scripts/s2-boot.sh > $O/pf74.log 2>&1; cp $O/pf74/boot-oneui9.img $O/oneui9-pf74.img
bash $S/src/sdcard/mkdtb.sh > /dev/null
bash $S/src/sdcard/mkboot.sh ~/oneui9/build/boot-oneui9.img ~/oneui9/scr/sd/panfrost-sd.dtb $O/oneui9-pf71-sd.img
bash $S/src/sdcard/mkboot.sh $O/oneui9-pf74.img ~/oneui9/scr/sd/panfrost-irq-emmc2-sd.dtb $O/oneui9-pf74-sd.img
for f in $O/*.img; do [ $(stat -c %s $f) -le 33554432 ]; cp $f $X/; cmp $f $X/$(basename $f); done; cd $X; sha256sum *.img > SHA256SUMS; cat SHA256SUMS; ls -la
