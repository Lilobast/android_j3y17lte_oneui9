#!/bin/bash
# kbuild.sh [make targets]: configure (first time) and build ~/oneui9/kernel/ril into ~/oneui9/kernel/out-ril like los24/scripts/54+64 (pf71 config
# + modem fragment). Without targets: Image and the device trees, then the checks of 54-build-bringup.sh.
set -eu -o pipefail
W=~/oneui9/kernel/ril; O=~/oneui9/kernel/out-ril; D=/mnt/e/Home/AI/LOS_J3/los24
export PATH=~/los24-kernel/clang-r584948/bin:/usr/bin:/bin
export KCFLAGS="-Wno-error=unused-variable -Wno-error=unused-function -Wno-error=unused-but-set-variable"
M="make -C $W O=$O ARCH=arm64 LLVM=1 LLVM_IAS=1 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip
 HOSTCC=clang HOSTCXX=clang++ HOSTLD=ld.lld CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=build"
C=$W/arch/arm64/configs; mkdir -p $O
CMD="earlycon=j3ram clk_ignore_unused loglevel=4 panic=3 sec_debug.base=0x100000@0x45100000 androidboot.selinux=permissive androidboot.j3sh=1 j3_permissive=1 j3_timeout=0 vt.global_cursor_default=0 androidboot.boot_devices=13540000.dwmmc0 exynos_reboot.force_recovery=1 androidboot.init_fatal_reboot_target=recovery printk.devkmsg=on j3_dsim_full_off=0${XCMD:-}"
if [ ! -f $O/.config ] || [ -n "${RECONF:-}" ]; then
  rm -f $O/.config; $M exynos850-a21snsxx_defconfig > /dev/null
  cd $O; ARCH=arm64 $W/scripts/kconfig/merge_config.sh -m -O $O $O/.config $C/j3y17lte_bringup.fragment $C/j3y17lte_panfrost.fragment $C/j3y17lte_modem.fragment > /dev/null
  $M olddefconfig > /dev/null; bash $W/scripts/config --file $O/.config --set-str CMDLINE "$CMD"; $M olddefconfig > /dev/null
  grep "J3_MODEM" $O/.config; diff <(grep -v "^#" $D/out/bringup/config-pf71) <(grep -v "^#" $O/.config) || true
fi
if [ $# -gt 0 ]; then flock ~/oneui9/kernel/build.lock nice -n 19 $M -j${J:-6} "$@" 2>&1 | grep -vE "^make|^  (CC|LD|AR|GEN|CHK|UPD|CALL|HOST|WRAP|DTC|DESCEND)" | head -${H:-80}; exit; fi
rm -f $O/arch/arm64/boot/Image
flock ~/oneui9/kernel/build.lock nice -n 19 $M -j${J:-6} Image exynos/exynos7570-j3y17lte-panfrost.dtb exynos/exynos7570-j3y17lte-panfrost-modem.dtb > $O/build.log 2>&1 || { grep -E "error|Error|undefined" $O/build.log | sort -u | head -40; echo BUILD FAILED; exit 1; }
grep -E "warning" $O/build.log | grep j3_modem | sort -u | head -20 || true
python3 -I $D/scripts/tools/check_call26.py $O/vmlinux.o > $O/call26.log || { grep BAD $O/call26.log | head; echo "CORRUPT OBJECTS"; exit 1; }
tail -1 $O/call26.log
isz=$(od -An -t u8 -j 16 -N 8 $O/arch/arm64/boot/Image | tr -d ' '); printf 'kernel footprint 0x%x, ends at 0x%x (limit 0x43000000)\n' $isz $(( 0x40080000 + isz )); [ $(( 0x40080000 + isz )) -lt $(( 0x43000000 )) ]
ls -la $O/arch/arm64/boot/Image $O/arch/arm64/boot/dts/exynos/*modem*.dtb; echo BUILD OK
