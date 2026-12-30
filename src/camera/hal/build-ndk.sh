#!/bin/bash
# j3cam-ndk: camera2 test program, linked against the libraries of the One UI image
set -e; SRC=$(dirname "$(readlink -f "$0")"); O=${O:-$HOME/oneui9/agents/cam/hal}; L=~/oneui9/build/root/system/lib64; cd ~/los24
C=prebuilts/clang/host/linux-x86/clang-r596125; I=out/soong/.intermediates; crt=$I/bionic/libc; A=android_arm64_armv8-a_cortex-a53; CR=$(ls -d $crt/crtbegin_dynamic/android_*arm64*cortex-a53 | head -1); CE=$(ls -d $crt/crtend_android/android_*arm64*cortex-a53 | head -1)
B="-isystem bionic/libc/include -isystem bionic/libc/kernel/uapi -isystem bionic/libc/kernel/uapi/asm-arm64 -isystem bionic/libc/kernel/android/uapi"
CX=$(tr ' ' '\n' < /mnt/e/Home/AI/LOS_J3/oneui9/agents/hw/ready/src/device.inc | grep -A1 "isystem\|^-I" | tr '\n' ' ')
$C/bin/clang++ -target aarch64-linux-android37 -march=armv8-a -O2 -mno-outline-atomics -fPIC -nostdlibinc -std=gnu++20 -fno-rtti -fno-exceptions -DANDROID -D__INTRODUCED_IN\(x\)= -Wall -Wno-unknown-attributes \
 -I libnativehelper/include_jni -I frameworks/av/camera/ndk/include -I frameworks/av/media/ndk/include -I frameworks/native/libs/nativewindow/include -I frameworks/native/include -I frameworks/native/libs/arect/include $CX -c $SRC/ndktest.cpp -o $O/obj/ndktest.o
$C/bin/clang++ -target aarch64-linux-android37 -fuse-ld=lld -nostdlib -Bdynamic -pie -Wl,-dynamic-linker,/system/bin/linker64 -Wl,--allow-shlib-undefined -Wl,-z,max-page-size=4096 -o $O/j3cam-ndk $CR/crtbegin_dynamic.o $O/obj/ndktest.o \
 $L/libcamera2ndk.so $L/libmediandk.so $L/libnativewindow.so $L/libbinder_ndk.so $L/liblog.so $L/libc++.so $L/bootstrap/libc.so $L/bootstrap/libm.so $L/bootstrap/libdl.so $CE/crtend_android.o
$C/bin/llvm-strip $O/j3cam-ndk; ls -la $O/j3cam-ndk; $C/bin/llvm-readelf -d $O/j3cam-ndk | grep -oE '\[.*\]' | tr '\n' ' '; echo
