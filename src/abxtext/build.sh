#!/bin/bash
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/abxtext; W=~/oneui9/agents/abxtext; mkdir -p $W/obj
L=~/los24; C=$L/prebuilts/clang/host/linux-x86/clang-r596125/bin; I=$L/out/soong/.intermediates; crt=$I/bionic/libc
rt=$(ls $L/prebuilts/clang/host/linux-x86/clang-r596125/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a | head -1)
B=$L/bionic/libc; T=android_arm64_armv8-a_cortex-a53
$C/clang --target=aarch64-linux-android37 -O2 -D_GNU_SOURCE -Wall -Wno-misleading-indentation -Wno-macro-redefined -Wno-nullability-completeness -fPIE -nostdlibinc -I$B/include -isystem $B/kernel/uapi/asm-arm64 -isystem $B/kernel/uapi -isystem $B/kernel/android/uapi -c $P/abxtext.c -o $W/obj/abxtext.o
$C/clang --target=aarch64-linux-android37 -static -nostdlib -fuse-ld=lld -Wl,--gc-sections -Wl,-z,max-page-size=4096 -o $W/abxtext $crt/crtbegin_static/$T/crtbegin_static.o $W/obj/abxtext.o -Wl,--start-group $crt/libc/${T}_static/libc.a $rt $(ls $L/prebuilts/clang/host/linux-x86/clang-r596125/lib/clang/*/lib/linux/aarch64/libunwind.a | head -1) -Wl,--end-group $crt/crtend_android/$T/crtend_android.o
$C/llvm-strip $W/abxtext; ls -la $W/abxtext
gcc -O1 -fsanitize=address,undefined -o $W/host $P/abxtext.c; cp $W/abxtext $P/../../logs-phone/run15/
