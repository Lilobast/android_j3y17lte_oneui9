# build.sh: o9pin (image) and o9hot (emulator only) with the LineageOS 24 compiler and bionic, output ~/oneui9/pinbin
set -e; F=~/oneui9/pinbin; mkdir -p $F; S=$(dirname "$(readlink -f "$0")"); cd ~/los24; C=prebuilts/clang/host/linux-x86/clang-r596125; I=out/soong/.intermediates/bionic; V=android_vendor_arm64_armv8-a_cortex-a53
for p in o9pin o9hot; do
$C/bin/clang -target aarch64-linux-android37 -O2 -fPIE -nostdlibinc -DANDROID -D_FILE_OFFSET_BITS=64 -Wall $(cat ~/oneui9/health.inc) -c $S/$p.c -o $F/$p.o
$C/bin/clang -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Wl,-dynamic-linker,/system/bin/linker64 -Wl,-z,max-page-size=4096 -Wl,--allow-shlib-undefined -s -o $F/$p $I/libc/crtbegin_dynamic/$V/crtbegin_dynamic.o $F/$p.o $I/libdl/libdl/${V}_shared/libdl.so $I/libc/libc/${V}_shared/libc.so $I/libc/crtend_android/$V/crtend_android.o; done
ls -la $F
