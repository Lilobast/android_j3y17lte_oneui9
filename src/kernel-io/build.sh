#!/bin/bash
# build.sh: pf71 kernel + BFQ storage scheduler (with groups) - DEBUG_ATOMIC_SLEEP. Same sources (cda9ba324), same device tree. Output ~/oneui9/kernel/out-io/arch/arm64/boot/Image
# The scheduler is only available, not chosen: oneui9-tune.sh "iosched 1" (or: echo bfq > /sys/block/mmcblk0/queue/scheduler).
set -eu -o pipefail
W=~/oneui9/kernel/src; O=~/oneui9/kernel/out-io; D=/mnt/e/Home/AI/LOS_J3/los24; mkdir -p $O; export PATH=$HOME/los24-kernel/clang-r584948/bin:/usr/bin:/bin
export KCFLAGS="-Wno-error=unused-variable -Wno-error=unused-function -Wno-error=unused-but-set-variable"
M="make -C $W O=$O ARCH=arm64 LLVM=1 LLVM_IAS=1 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip HOSTCC=clang HOSTCXX=clang++ HOSTLD=ld.lld CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=build"
[ -z "$(git -C $W status --porcelain | head -1)" ]
cp $D/out/bringup/config-pf71 $O/.config; bash $W/scripts/config --file $O/.config -e IOSCHED_BFQ -e BFQ_GROUP_IOSCHED -d DEBUG_ATOMIC_SLEEP; $M olddefconfig > /dev/null
echo "config changes against pf71:"; diff <(grep -v "^#" $D/out/bringup/config-pf71 | sort) <(grep -v "^#" $O/.config | sort) || true
s=$(date +%s); flock ~/oneui9/kernel/build.lock nice -n 19 $M -j6 Image exynos/exynos7570-j3y17lte-panfrost.dtb > $O/build.log 2>&1 || { grep -E "error|Error|undefined" $O/build.log | sort -u | head -40; echo BUILD FAILED; exit 1; }
python3 -I $D/scripts/tools/check_call26.py $O/vmlinux.o > $O/call26.log || { grep BAD $O/call26.log | head; echo "CORRUPT OBJECTS"; exit 1; }; tail -1 $O/call26.log
isz=$(od -An -t u8 -j 16 -N 8 $O/arch/arm64/boot/Image | tr -d ' '); printf 'kernel ends at 0x%x (limit 0x43000000)\n' $(( 0x40080000 + isz )); [ $(( 0x40080000 + isz )) -lt $(( 0x43000000 )) ]
ls -la $O/arch/arm64/boot/Image; sha256sum $O/arch/arm64/boot/dts/exynos/exynos7570-j3y17lte-panfrost.dtb; echo "BUILD OK $(( $(date +%s)-s )) s"
