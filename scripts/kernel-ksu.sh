#!/bin/bash
# Optional kernel with KernelSU-Next: copy of the normal source (~/oneui9/kernel/all, unchanged) in ~/oneui9/ksu/k + official source, branch legacy, in ~/oneui9/ksu/KernelSU-Next.
# KALLSYMS_ALL: it looks up sys_call_table by name, and that is data, not code.
# KernelSU-Next's Kbuild patches SELinux/seccomp/namespace files of the copy itself. Result: ~/oneui9/ksu/out/Image-on (same config and command line as Image-on of the normal kernel)
set -eu -o pipefail; B=~/oneui9/ksu; W=$B/k; O=$B/out; N=~/oneui9/kernel; date; exec 9>$N/build.lock; flock 9; cd $W
[ -e drivers/kernelsu ] || ln -s ../../KernelSU-Next/kernel drivers/kernelsu
grep -q kernelsu drivers/Makefile || printf '\nobj-$(CONFIG_KSU) += kernelsu/\n' >> drivers/Makefile
grep -q kernelsu drivers/Kconfig || sed -i '/^endmenu/i source "drivers/kernelsu/Kconfig"' drivers/Kconfig
# our kernel has copy_to_kernel_nofault() already (backport), KernelSU-Next goes by the version number
sed -i 's/^#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 8, 0)$/#if 0 \/* J3: backported *\//' $B/KernelSU-Next/kernel/hook/patch_memory.c; grep -q "J3: backported" $B/KernelSU-Next/kernel/hook/patch_memory.c
python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/src/kernel-ksu-hooks.py $W
mkdir -p $O; [ -s $O/.config ] || cp $N/out-all/.config $O/.config
export PATH=$HOME/los24-kernel/clang-r584948/bin:/usr/bin:/bin KCFLAGS="-Wno-error=unused-variable -Wno-error=unused-function -Wno-error=unused-but-set-variable"
M="make -C $W O=$O ARCH=arm64 LLVM=1 LLVM_IAS=1 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip HOSTCC=clang HOSTCXX=clang++ HOSTLD=ld.lld CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=builder KBUILD_BUILD_HOST=build"
X="j3_modem=1 androidboot.j3ril=1 j3_camera=1 androidboot.j3gps=1"; c=$(sed -n 's/^CONFIG_CMDLINE="\(.*\)"$/\1/p' $O/.config | sed "s/ $X\$//")
bash scripts/config --file $O/.config -e KSU -d KSU_KPROBES_HOOK -e KSU_SYSCALL_TABLE_HOOK -d KSU_MANUAL_HOOK -d KSU_DEBUG -e KALLSYMS_ALL --set-str CMDLINE "$c $X"; $M olddefconfig > /dev/null
echo "config against the normal kernel:"; diff <(grep -v CMDLINE= $N/out-all/.config | sort) <(grep -v CMDLINE= $O/.config | sort) || true
for x in KSU KSU_SYSCALL_TABLE_HOOK KALLSYMS_ALL VIDEO_J3_FIMC_IS2 J3_MODEM J3_GNSS J3_TMU; do grep -q "^CONFIG_$x=y" $O/.config || { echo "MISSING $x"; exit 1; }; done
s=$(date +%s); nice -n 10 $M -j${J:-6} Image > $O/build.log 2>&1 || { grep -E "error|undefined" $O/build.log | sort -u | head -20; echo BUILD FAILED; exit 1; }
python3 -I /mnt/e/Home/AI/LOS_J3/los24/scripts/tools/check_call26.py $O/vmlinux.o > $O/call26.log || { echo "CORRUPT OBJECTS"; exit 1; }
llvm-nm $O/vmlinux | grep -E " sys_call_table$| ksu_sth_" | sed -n 1,5p; { grep -E "^-- KernelSU-Next|^-- KSU_NEXT" $O/build.log || true; } | cut -c1-120; cp $O/arch/arm64/boot/Image $O/Image-on; z=$(od -An -t u8 -j 16 -N 8 $O/Image-on | tr -d ' '); printf 'ends at 0x%x (limit 0x43000000)\n' $((0x40080000+z)); [ $((0x40080000+z)) -lt $((0x43000000)) ]
ls -la $O/Image-on; echo "BUILD OK $(( $(date +%s)-s )) s"
