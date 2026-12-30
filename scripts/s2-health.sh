#!/bin/bash
# builds src/health_seh.cpp -> ~/oneui9/health_seh with LOS 24's libraries (reads ~/los24, writes only ~/oneui9)
set -e; cd ~/los24; C=prebuilts/clang/host/linux-x86/clang-r596125; W=~/oneui9; S=/mnt/e/Home/AI/LOS_J3/oneui9
U=out/soong/.intermediates/hardware/samsung/aidl/health/android.hardware.health-service.samsung/android_vendor_arm64_armv8-a_cortex-a53/unstripped/android.hardware.health-service.samsung.rsp
crt=out/soong/.intermediates/bionic/libc
[ -s $W/health.inc ]; inc=$(cat $W/health.inc)  # include paths of Health.cpp, taken from out/soong/build.lineage_j3y17lte.*.ninja
$C/bin/clang++ -target aarch64-linux-android37 -march=armv8-a -mcpu=cortex-a53 -O2 -fPIE -std=gnu++20 -fno-rtti -fno-exceptions -nostdlibinc -D__ANDROID_VNDK__ -D__ANDROID_VENDOR__ -D__ANDROID_VENDOR_API__=202604 -DANDROID -flto=thin -fsplit-lto-unit $inc -c $S/src/health_seh.cpp -o $W/scr/health_seh.o
$C/bin/clang++ -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Bdynamic -flto=thin -fsplit-lto-unit -march=armv8-a -mcpu=cortex-a53 -Wl,--gc-sections -Wl,--no-undefined -Wl,--fix-cortex-a53-843419 -Wl,-z,max-page-size=4096 -Wl,-z,relro -Wl,-z,now -Wl,-dynamic-linker,/system/bin/linker64 -o $W/health_seh \
 $crt/crtbegin_dynamic/android_vendor_arm64_armv8-a_cortex-a53/crtbegin_dynamic.o $W/scr/health_seh.o $(tr ' ' '\n' < $U | grep -v 'Health\.o$') $crt/crtend_android/android_vendor_arm64_armv8-a_cortex-a53/crtend_android.o
$C/bin/llvm-strip $W/health_seh; $C/bin/llvm-readelf -d $W/health_seh | grep NEEDED | grep -oE '\[.*\]' | tr '\n' ' '; ls -la $W/health_seh
