# WSL: emulator-only kernel in out-emu: same sources, but the fixed Exynos addresses point to RAM. Never flash it. Sources are restored afterwards
set -e; X=~/los24-kernel/mfc-tree; N=$X/exynos7570-4.19; [ -d $X/out-emu ] || cp -a $X/out $X/out-emu
F="arch/arm64/mm/ioremap.c arch/arm64/kernel/smccc-call.S arch/arm64/kernel/exynos-smc.S drivers/media/platform/s5p-mfc/s5p_mfc_hrvc.c $EXTRA"; mkdir -p $X/work/orig; restore(){ for f in $F; do cp -p $X/work/orig/$(basename $f) $N/$f; done; }
for f in $F; do cp -p $N/$f $X/work/orig/; done; trap restore EXIT
# registers below 0x40000000 (not the interrupt controller) -> RAM at 0x60000000; SMC calls answer 0
sed -i 's|^\tphys_addr &= PAGE_MASK;|\tphys_addr \&= PAGE_MASK;\n\tif (phys_addr < 0x40000000 \&\& (phys_addr >> 24) != 8)\n\t\tphys_addr = 0x60000000 + (phys_addr \& 0x1fffffff);|' $N/arch/arm64/mm/ioremap.c
sed -i 's|^\tSMCCC\tsmc|\tSMCCC\t"mov x0,"|' $N/arch/arm64/kernel/smccc-call.S; sed -i -E 's|smc[ \t]*#[ ]*0|mov x0, #0|' $N/arch/arm64/kernel/exynos-smc.S
# without a real MFC nothing answers the bus stop request
sed -i 's|hrvc_sfr_read(SFR_BUS_RESET_CTRL) \& 2)|hrvc_sfr_read(SFR_BUS_RESET_CTRL) \& 1)|' $N/drivers/media/platform/s5p-mfc/s5p_mfc_hrvc.c; grep -c 'CTRL) & 1)' $N/drivers/media/platform/s5p-mfc/s5p_mfc_hrvc.c
grep -n "0x60000000" $N/arch/arm64/mm/ioremap.c; [ -n "$EDIT" ] && (cd $N; bash -c "$EDIT")
export PATH=~/los24-kernel/clang-r584948/bin:/usr/bin:/bin KCFLAGS="-Wno-error=unused-variable -Wno-error=unused-function -Wno-error=unused-but-set-variable"
nice -n 19 make -C $N O=$X/out-emu ARCH=arm64 LLVM=1 LLVM_IAS=1 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip HOSTCC=clang HOSTCXX=clang++ HOSTLD=ld.lld CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=emu KBUILD_BUILD_HOST=emu -j5 Image > $X/emu-build.log 2>&1 || { grep -A5 "error:" $X/emu-build.log | head -20; exit 1; }
echo EMU-KERNEL-DONE
