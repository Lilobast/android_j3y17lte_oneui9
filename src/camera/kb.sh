#!/bin/bash
# kb.sh [make targets]: build my camera kernel tree (~/oneui9/kernel/cam) with the pf71 config + the camera option.
# Copy of los24/scripts/{53-kbuild,54-build-bringup}.sh with own paths. kb.sh config = (re)make the configuration.
set -u; SRC=~/oneui9/kernel/cam; OUT=${OUT:-~/oneui9/kernel/out-cam}; J=6; LOCK=~/oneui9/kernel/build.lock
export PATH=$HOME/los24-kernel/clang-r584948/bin:/usr/bin:/bin
M="make -C $SRC O=$OUT ARCH=arm64 LLVM=1 LLVM_IAS=1 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip HOSTCC=clang HOSTCXX=clang++ HOSTLD=ld.lld CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- CROSS_COMPILE_ARM32=arm-linux-gnueabi- KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=build"
export KCFLAGS="-Wno-error=unused-variable -Wno-error=unused-function -Wno-error=unused-but-set-variable"
CMDLINE="earlycon=j3ram clk_ignore_unused loglevel=4 panic=3 sec_debug.base=0x100000@0x45100000 androidboot.selinux=permissive androidboot.j3sh=1 j3_permissive=1 j3_timeout=0 vt.global_cursor_default=0 androidboot.boot_devices=13540000.dwmmc0 exynos_reboot.force_recovery=1 androidboot.init_fatal_reboot_target=recovery printk.devkmsg=on j3_dsim_full_off=0"
mkdir -p $OUT
if [ "${1:-}" = config ] || [ ! -f $OUT/.config ]; then
  C=$SRC/arch/arm64/configs; F="$C/j3y17lte_bringup.fragment $C/j3y17lte_panfrost.fragment"; [ -f $C/j3y17lte_camera.fragment ] && F="$F $C/j3y17lte_camera.fragment"
  rm -f $OUT/.config; $M exynos850-a21snsxx_defconfig >/dev/null || exit 1
  ARCH=arm64 $SRC/scripts/kconfig/merge_config.sh -m -O $OUT $OUT/.config $F >/dev/null
  $M olddefconfig >/dev/null; bash $SRC/scripts/config --file $OUT/.config --set-str CMDLINE "$CMDLINE"; $M olddefconfig >/dev/null
  cat $F | grep "^CONFIG_" | grep -v CMDLINE= | sort -u | while read -r l; do grep -qxF "$l" $OUT/.config || echo "not applied (or overridden): $l"; done
  [ "${1:-}" = config ] && shift; [ $# = 0 ] && exit 0
fi
s=$(date +%s); flock $LOCK nice -n 19 ionice -c3 $M -j$J "$@" 2>&1; rc=$?; echo "rc=$rc $(( $(date +%s)-s ))s"; exit $rc
