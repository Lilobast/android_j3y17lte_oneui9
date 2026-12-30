# build.sh: o9nohal with the LineageOS 24 compiler, bionic and libbinder_ndk, output ~/oneui9/pinbin/o9nohal
set -e; F=~/oneui9/pinbin; S=$(dirname "$(readlink -f "$0")"); cd ~/los24; C=prebuilts/clang/host/linux-x86/clang-r596125; I=out/soong/.intermediates; V=android_vendor_arm64_armv8-a_cortex-a53
N=frameworks/native/libs/binder/ndk; B=$I/bionic
$C/bin/clang -target aarch64-linux-android37 -O2 -fPIE -nostdlibinc -DANDROID -Wall -x c++ -std=c++20 -fno-exceptions -fno-rtti -nostdinc++ -I$N/include_ndk -I$N/include_platform $(cat ~/oneui9/health.inc) -c $S/o9nohal.c -o $F/o9nohal.o
$C/bin/clang -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Wl,-dynamic-linker,/system/bin/linker64 -Wl,-z,max-page-size=4096 -Wl,--allow-shlib-undefined -s -o $F/o9nohal $B/libc/crtbegin_dynamic/$V/crtbegin_dynamic.o $F/o9nohal.o \
 $(ls $I/$N/libbinder_ndk/${V}_shared/libbinder_ndk.so) $B/libdl/libdl/${V}_shared/libdl.so $B/libc/libc/${V}_shared/libc.so $B/libc/crtend_android/$V/crtend_android.o
Y=~/oneui9/build/root/system; U=$($C/bin/llvm-nm -D --undefined-only $F/o9nohal | awk '{print $2}' | sed 's/@.*//' | grep '^A'); D=$($C/bin/llvm-nm -D --defined-only $Y/lib64/libbinder_ndk.so | awk '{print $3}' | sed 's/@.*//')
for u in $U; do echo "$D" | grep -qx "$u" && echo "ok $u" || { echo "MISSING $u"; exit 1; }; done; ls -la $F/o9nohal; $C/bin/llvm-readelf -d $F/o9nohal | grep NEEDED
