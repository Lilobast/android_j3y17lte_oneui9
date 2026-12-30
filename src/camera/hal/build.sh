#!/bin/bash
# camera.universal7570.so (64-bit camera HAL + torch) and j3cam-test, with LOS 24's compiler and libraries (reads ~/los24, writes $O)
set -e; SRC=$(dirname "$(readlink -f "$0")"); O=${O:-$HOME/oneui9/agents/cam/hal}; mkdir -p $O/obj; cd ~/los24
DI=$SRC/device.inc
C=prebuilts/clang/host/linux-x86/clang-r596125; I=out/soong/.intermediates; A=android_vendor_arm64_armv8-a_cortex-a53; crt=$I/bionic/libc
M=$I/hardware/lineage/interfaces/camera/aidl/device/camera.device-impl.lineage/${A}_shared; J=external/libjpeg-turbo
T="-target aarch64-linux-android37 -march=armv8-a -mcpu=cortex-a53 -O2 -fPIC -nostdlibinc -D__ANDROID_VNDK__ -D__ANDROID_VENDOR__ -D__ANDROID_VENDOR_API__=202604 -DANDROID -DNDEBUG -D_FORTIFY_SOURCE=2 -fstack-protector-strong -flto=thin -fsplit-lto-unit -ffunction-sections -fdata-sections -fvisibility=hidden"
INC="-I $SRC/inc $(cat $DI) -I hardware/samsung_slsi-linaro/exynos/include -I $J/src -I $J"
one(){ if [ ! -f $O/obj/$1.o ] || [ -n "$(find $SRC -newer $O/obj/$1.o -name '*.h' -o -newer $O/obj/$1.o -name $1.cpp)" ]; then
 $C/bin/clang++ $T -std=gnu++20 -fno-rtti -fno-exceptions -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers $INC -c $SRC/$1.cpp -o $O/obj/$1.o || { rm -f $O/obj/$1.o; return 1; }; fi; }
P=(); for f in module device characteristics rawsource pipeline testpattern jpeg test; do one $f & P+=($!); done; for p in ${P[@]}; do wait $p; done
R=$(tr ' ' '\n' < $M/unstripped/camera.device-impl.lineage.so.rsp); [ -n "$R" ]
JP=$I/external/libjpeg-turbo/libjpeg_static_ndk/android_arm64_armv8-a_cortex-a53_static/libjpeg_static_ndk.a
LIBS="$JP $(grep -E 'libclang_rt|/(libcamera_metadata|liblog|libcutils|libui|libutils|libc\+\+|libc|libm|libdl)\.so$' <<< "$R")"
L="$C/bin/clang++ -target aarch64-linux-android37 -fuse-ld=lld -nostdlib -Bdynamic -flto=thin -fsplit-lto-unit -march=armv8-a -mcpu=cortex-a53 -Wl,--gc-sections -Wl,--no-undefined -Wl,--fix-cortex-a53-843419 -Wl,-z,max-page-size=4096 -Wl,-z,relro -Wl,-z,now -Wl,--exclude-libs,libjpeg_static_ndk.a"
o(){ for x; do echo $O/obj/$x.o; done; }
$L -shared -Wl,-soname,camera.universal7570.so -o $O/camera.universal7570.so $crt/crtbegin_so/$A/crtbegin_so.o $(o module device characteristics rawsource pipeline testpattern jpeg) $LIBS $crt/crtend_so/$A/crtend_so.o &
$L -pie -Wl,-dynamic-linker,/system/bin/linker64 -o $O/j3cam-test $crt/crtbegin_dynamic/$A/crtbegin_dynamic.o $(o test rawsource pipeline testpattern jpeg) $LIBS $crt/crtend_android/$A/crtend_android.o & wait %1; wait
for f in camera.universal7570.so j3cam-test; do $C/bin/llvm-strip $O/$f; ls -la $O/$f; $C/bin/llvm-readelf -d $O/$f | grep -oE '\[.*\]' | tr '\n' ' '; echo; done
$C/bin/llvm-readelf --dyn-syms $O/camera.universal7570.so | grep -v UND | grep "HMI\|GLOBAL"
