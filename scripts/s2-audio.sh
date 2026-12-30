#!/bin/bash
# builds src/audio_service64.cpp -> ~/oneui9/audio_service64 (reads ~/los24, writes only ~/oneui9)
set -e; T=~/los24; C=$T/prebuilts/clang/host/linux-x86/clang-r596125; O=$T/out/target/product/j3y17lte/system; I=$T/out/soong/.intermediates; W=~/oneui9; S=/mnt/e/Home/AI/LOS_J3/oneui9
crt=$(find $I/bionic/libc/crtbegin_dynamic $I/bionic/libc/crtend_android -path "*android_vendor_arm64*" -name "crt*.o" 2>/dev/null | sort | grep -E "/crt(begin_dynamic|end_android).o" | head -9); [ -n "$crt" ] || crt=$(find $I/bionic/libc -path "*arm64*" \( -name crtbegin_dynamic.o -o -name crtend_android.o \) | head -2)
cb=$(echo "$crt" | grep crtbegin | head -1); ce=$(echo "$crt" | grep crtend | head -1)
libc=$(find $I/bionic/libc/libc -path "*arm64*shared*" -name libc.so 2>/dev/null | grep -v unstripped | head -1)
$C/bin/clang++ --target=aarch64-linux-android35 -march=armv8-a -mcpu=cortex-a53 -O2 -fPIE -std=c++20 -fno-rtti -nostdlibinc -D__ANDROID_VENDOR__ -D__ANDROID_VNDK__ \
 -isystem $C/android_libc++/platform/aarch64/include/c++/v1 -isystem $C/include/c++/v1 -isystem $T/bionic/libc/include -isystem $T/bionic/libc/kernel/uapi/asm-arm64 -isystem $T/bionic/libc/kernel/uapi -isystem $T/bionic/libc/kernel/android/uapi \
 -I$T/system/libhidl/base/include -I$T/system/libhidl/transport/include -I$T/system/libhwbinder/include -I$T/system/core/libutils/include -I$T/system/core/libutils/binder/include -I$T/system/core/libcutils/include -I$T/system/libfmq/base -I$T/system/logging/liblog/include -I$T/system/core/libsystem/include -I$T/system/libbase/include \
 $(find $I/system/libhidl/transport -maxdepth 6 -type d -path "*genc++_headers*/gen" | sed 's/^/-I/') \
 -c $S/src/audio_service64.cpp -o $W/scr/as64.o
$C/bin/ld.lld -pie -m aarch64linux --dynamic-linker /system/bin/linker64 -z max-page-size=4096 -z now -z relro --hash-style=gnu --allow-shlib-undefined -o $W/audio_service64 $cb $W/scr/as64.o $O/vendor/lib64/libhidlbase.so $O/vendor/lib64/libutils.so $O/vendor/lib64/libc++.so $libc $(ls $C/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a | head -1) $ce
$C/bin/llvm-strip $W/audio_service64; $C/bin/llvm-readelf -d $W/audio_service64 | grep NEEDED; $C/bin/llvm-readelf -lW $W/audio_service64 | grep -E "interpreter|NOTE"; ls -la $W/audio_service64
