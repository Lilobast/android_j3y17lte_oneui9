#!/bin/bash
# kimages.sh: the kernels for the phone test -> ~/oneui9/agents/ril/kout: Image-modem (j3_modem=1), Image-radio (j3_modem=1 androidboot.j3ril=1:
# One UI also sees the radio services), Image-off (neither; built last, so the tree stays configured "off"), and the device trees.
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; O=~/oneui9/kernel/out-ril; K=~/oneui9/agents/ril/kout; rm -rf $K; mkdir -p $K; D=$O/arch/arm64/boot/dts/exynos
one(){ XCMD="$2" RECONF=1 bash $P/kbuild.sh > $K/$1.log || { tail -20 $K/$1.log; exit 1; }; tail -1 $K/$1.log; cp $O/arch/arm64/boot/Image $K/Image-$1; cp $O/.config $K/config-$1; }
one modem " j3_modem=1"; one radio " j3_modem=1 androidboot.j3ril=1"; one off ""
cp $D/exynos7570-j3y17lte-panfrost-modem.dtb $D/exynos7570-j3y17lte-panfrost.dtb $K/
for i in off modem radio; do n=$(grep -ac "j3_dsim_full_off=0 j3_modem=1" $K/Image-$i || true); r=$(grep -ac "j3_modem=1 androidboot.j3ril=1" $K/Image-$i || true); echo "$i: modem switch $n, radio switch $r"; done
cd $K; sha256sum Image-* *.dtb > SHA256; cat SHA256; date
