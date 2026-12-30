# WSL: run the firmware blob in QEMU (see main.c). 10 s
set -e; H=/mnt/e/Home/AI/LOS_J3/los24/work/phase6/mfc; W=~/los24-kernel/mfc-tree/work/emu; mkdir -p $W; cd $W; cp $H/emu/start.S $H/emu/main.c $H/small.h264 ../mfc_fw.bin .
B=~/los24-kernel/clang-r584948/bin; $B/clang --target=aarch64-none-elf -mcpu=cortex-a53 -mgeneral-regs-only -O1 -ffreestanding -fno-stack-protector -mno-outline-atomics -nostdlib -fuse-ld=lld -Wl,-Ttext=0x48000000 -Wl,--build-id=none --ld-path=$B/ld.lld -Wno-unused-command-line-argument -o emu.elf start.S main.c
Q=~/los24/prebuilts/android-emulator/trusty-x86_64; timeout ${T:-20} $Q/bin/qemu-system-aarch64 -L $Q/share/qemu -M virt -cpu cortex-a53 -m 512 -nographic -monitor none -serial stdio -kernel emu.elf $QX < /dev/null || echo "exit $?"
