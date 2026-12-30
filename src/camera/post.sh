#!/bin/bash
# checks of a finished kernel build (as 54-build-bringup.sh does)
O=${OUT:-$HOME/oneui9/kernel/out-cam}; cd $O; ls -la arch/arm64/boot/Image arch/arm64/boot/dts/exynos/*j3y17lte-{camera,panfrost}.dtb
python3 -I /mnt/e/Home/AI/LOS_J3/los24/scripts/tools/check_call26.py vmlinux.o > ~/oneui9/agents/cam/call26.log; echo "call26 rc=$? $(tail -1 ~/oneui9/agents/cam/call26.log)"
isz=$(od -An -t u8 -j 16 -N 8 arch/arm64/boot/Image | tr -d ' '); printf 'kernel footprint 0x%x, ends at 0x%x (limit 0x43000000)\n' $isz $((0x40080000 + isz))
grep -c " [tT] .*\(j3is\|fimc_is\)" System.map; grep " __initcall_.*\(is_\|j3\|cis_\|3l2\|5e3\|dw9807\|eeprom\|fimc\)" System.map | sed 's/.*__initcall_//' | tr '\n' ' '
grep "VIDEO_J3\|CONFIG_VMAP_STACK\|CONFIG_CFI\|CONFIG_KASLR\|CONFIG_RANDOMIZE_BASE" .config
