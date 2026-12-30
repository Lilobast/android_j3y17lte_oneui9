#!/bin/bash
# builds src/gltest.c -> ~/oneui9/gltest (run on the phone from /data/local/tmp)
set -e; cd ~/los24; C=prebuilts/clang/host/linux-x86/clang-r596125; W=~/oneui9; S=/mnt/e/Home/AI/LOS_J3/oneui9; I=out/soong/.intermediates/bionic; V=android_vendor_arm64_armv8-a_cortex-a53
$C/bin/clang -target aarch64-linux-android37 -O1 -fPIE -nostdlibinc -DANDROID -Wno-everything $(cat $W/health.inc) -Iframeworks/native/opengl/include -c $S/src/gltest.c -o $W/scr/gltest.o
$C/bin/clang -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Wl,-dynamic-linker,/system/bin/linker64 -Wl,-z,max-page-size=4096 -Wl,--allow-shlib-undefined -o $W/gltest $I/libc/crtbegin_dynamic/$V/crtbegin_dynamic.o $W/scr/gltest.o $W/build/root/system/lib64/libEGL.so $W/build/root/system/lib64/libGLESv2.so $I/libc/libc/${V}_shared/libc.so $I/libc/crtend_android/$V/crtend_android.o
ls -la $W/gltest; cp $W/gltest $S/logs-phone/gltest
