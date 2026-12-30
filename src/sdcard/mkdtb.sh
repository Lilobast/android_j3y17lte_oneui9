# mkdtb.sh: device trees with the SD slot, for the plain (pf71) and the irq+HS200 (pf74) versions. Output ~/oneui9/scr/sd
set -e; K=~/oneui9/kernel/src; D=$K/arch/arm64/boot/dts/exynos; O=~/oneui9/scr/sd; mkdir -p $O; S=$(dirname "$(readlink -f "$0")")
DTC=$(ls ~/oneui9/eout/scripts/dtc/dtc)
for v in panfrost panfrost-irq panfrost-irq-emmc1 panfrost-irq-emmc2; do for x in "" -sd; do
 { cat <<I
#include "exynos7570-j3y17lte-$v.dts"
I
 [ -z "$x" ] || echo "#include \"$S/exynos7570-j3y17lte-sd.dtsi\""; } > $O/$v$x.dts
 cpp -nostdinc -undef -D__DTS__ -x assembler-with-cpp -I $D -I $K/arch/arm64/boot/dts -I $K/include -I $K/scripts/dtc/include-prefixes $O/$v$x.dts | $DTC -@ -O dtb -o $O/$v$x.dtb -b 0 -Wno-unit_address_vs_reg - 2>&1 | grep -iE "error|dwmmc_?2|sd" || true
done; $DTC -I dtb -O dts $O/$v.dtb 2>/dev/null > $O/a; $DTC -I dtb -O dts $O/$v-sd.dtb 2>/dev/null > $O/b; echo "== $v: $(diff $O/a $O/b | grep -c '^<') lines removed, $(diff $O/a $O/b | grep -c '^>') added"; done; ls -la $O/*.dtb
