#!/bin/bash
# build.sh: builds the GPS parts into ~/oneui9/agents/gps/out: gps32 (private 32-bit root), j3gps (launcher), j3gnss (64-bit location service), and the test
# programs in out/test. Reads the LineageOS 18.1/24 builds and the 18.1 vendor blobs only. Samsung's files stay on this PC.
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/gnss; W=~/oneui9/agents/gps; O=$W/out; R=$O/gps32; V=~/los24-ref/vendor-18.1-j3y17lte/proprietary/vendor; L8=~/los18; S=$L8/out/target/product/j3y17lte/system
L=~/los24; CC=$L/prebuilts/clang/host/linux-x86/clang-r596125; C=$CC/bin; I=$L/out/soong/.intermediates; crt=$I/bionic/libc; B=$L/bionic/libc; T=android_arm64_armv8-a_cortex-a53; TV=android_vendor_arm64_armv8-a_cortex-a53
mkdir -p $O/test $W/obj; rt=$(ls $CC/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a | head -1); uw=$(ls $CC/lib/clang/*/lib/linux/aarch64/libunwind.a | head -1)
# 1. launcher, 64-bit static
$C/clang --target=aarch64-linux-android37 -O2 -D_GNU_SOURCE -Wall -Wno-misleading-indentation -Wno-macro-redefined -Wno-nullability-completeness -fPIE -nostdlibinc -I$B/include -isystem $B/kernel/uapi/asm-arm64 -isystem $B/kernel/uapi -isystem $B/kernel/android/uapi -c $P/j3gps.c -o $W/obj/j3gps.o
$C/clang --target=aarch64-linux-android37 -static -nostdlib -fuse-ld=lld -Wl,--gc-sections -Wl,-z,max-page-size=4096 -o $O/j3gps $crt/crtbegin_static/$T/crtbegin_static.o $W/obj/j3gps.o -Wl,--start-group $crt/libc/${T}_static/libc.a $rt $uw -Wl,--end-group $crt/crtend_android/$T/crtend_android.o; $C/llvm-strip $O/j3gps
# 2. 32-bit root
rm -rf ${R:?}; mkdir -p $R/{dev,proc,sys,data,mnt,apex,linkerconfig,system/{bin,lib,etc},vendor/{bin/hw,lib/hw,etc/gnss}}; ln -s /system/etc $R/etc
A=$S/apex/com.android.runtime; cp $A/bin/linker $R/system/bin/; cp $A/lib/bionic/*.so $R/system/lib/
cp $V/bin/hw/gpsd $R/vendor/bin/hw/; cp $V/lib/hw/gps.default.so $R/vendor/lib/hw/; cp $V/etc/gnss/gps.cfg $R/vendor/etc/gnss/; cp $S/vendor/lib/libshim_gps.so $R/vendor/lib/ # the 18.1 linker loads the shim for gpsd by itself
python3 -I - "$S" "$R" <<'PY'
import sys,os,subprocess,shutil
S,R=sys.argv[1:3]; dirs=[R+"/system/lib",R+"/vendor/lib",S+"/vendor/lib",S+"/lib"]
def need(p): return [l.split("[")[1].split("]")[0] for l in subprocess.run(["readelf","-d",p],capture_output=True,text=True).stdout.splitlines() if "(NEEDED)" in l]
todo=[R+"/vendor/bin/hw/gpsd",R+"/vendor/lib/hw/gps.default.so",R+"/vendor/lib/libshim_gps.so"]; seen=set()
while todo:
    p=todo.pop()
    for l in need(p):
        if l in seen: continue
        seen.add(l); f=next((d+"/"+l for d in dirs if os.path.exists(d+"/"+l)),None)
        if not f: sys.exit("MISSING "+l+" for "+p)
        todo.append(f)
        if not f.startswith(R): shutil.copy(f,R+"/system/lib/")
print("libraries:"," ".join(sorted(seen)))
PY
# 3. forwarder and the fake library, 32-bit, against the 18.1 C library
B8=$L8/bionic/libc; c8=$L8/out/soong/.intermediates/bionic/libc; a8=android_arm_armv8-a_cortex-a53
I8="-nostdlibinc -isystem $B8/include -isystem $B8/kernel/uapi/asm-arm -isystem $B8/kernel/uapi -isystem $B8/kernel/android/uapi -I$L8/hardware/libhardware/include -I$L8/system/core/libcutils/include -I$L8/system/core/libsystem/include -I$L8/system/core/liblog/include -I$P"
F8="--target=armv7a-linux-androideabi30 -march=armv7-a -mfloat-abi=softfp -mfpu=neon -O2 -Wall -Wno-nullability-completeness -Wno-macro-redefined -Wno-misleading-indentation -Wno-deprecated-declarations -Wno-unused-parameter -fPIC"
$C/clang $F8 $I8 -fPIE -c $P/gpsfwd.c -o $W/obj/gpsfwd.o
$C/clang $F8 -pie -nostdlib -fuse-ld=lld -Wl,-dynamic-linker,/system/bin/linker -Wl,--no-undefined -Wl,-z,max-page-size=4096 -Wl,--hash-style=both -o $R/vendor/bin/gpsfwd $c8/crtbegin_dynamic/$a8/crtbegin_dynamic.o $W/obj/gpsfwd.o -L$R/system/lib -lc -ldl -llog $L8/prebuilts/ndk/current/platforms/android-29/arch-arm/usr/lib/crtend_android.o
$C/clang $F8 $I8 -shared -nostdlib -fuse-ld=lld -Wl,-soname,gps.default.so -Wl,--no-undefined -o $O/test/gps.default.so $P/test/fake_gps.c -L$R/system/lib -lc
$C/clang $F8 -fvisibility=hidden $I8 -shared -nostdlib -fuse-ld=lld -Wl,-soname,libgpsguard.so -Wl,--no-undefined -o $R/vendor/lib/libgpsguard.so $P/gpsguard.c -L$R/system/lib -lc -ldl
$C/llvm-strip $R/vendor/bin/gpsfwd $R/vendor/lib/libgpsguard.so; find $R -type f -print0 | xargs -0 chmod 644; chmod 755 $R/system/bin/* $R/vendor/bin/gpsfwd $R/vendor/bin/hw/*
# 4. location service, 64-bit, AIDL android.hardware.gnss version 7 (the frozen one, same hash as in One UI's framework)
G=$L/hardware/interfaces/gnss/aidl/aidl_api/android.hardware.gnss/7; h=$(head -1 $G/.hash); strings ~/oneui9/build/root/system/lib64/android.hardware.gnss-V7-cpp.so | grep -qx "$h" || { echo "interface hash is not One UI's"; exit 1; }
if [ ! -s $W/aidl.ok ]; then rm -rf $W/aidl $W/aidlh; (cd $L; $L/out/host/linux-x86/bin/aidl --lang=ndk --structured --stability=vintf --min_sdk_version=35 --version 7 --hash $h -I $G -h $W/aidlh -o $W/aidl $(find $G -name '*.aidl')); echo $h > $W/aidl.ok; fi
inc=$(python3 -I -c "
import os
t=open(os.path.expanduser('~/oneui9/health.inc')).read().replace('-isystem ','-I').split()
print(' '.join(('-isystem ' if x[2:].startswith('bionic') else '-I')+x[2:] for x in t if 'health' not in x))")
f64="-target aarch64-linux-android37 -march=armv8-a -mcpu=cortex-a53 -Os -fPIE -std=gnu++20 -fno-rtti -fno-exceptions -ffunction-sections -fdata-sections -nostdlibinc -D__ANDROID_VNDK__ -D__ANDROID_VENDOR__ -D__ANDROID_VENDOR_API__=202604 -DANDROID -DNDEBUG -Wno-everything -Werror=return-type -I$W/aidlh -I$P"
cd $L; mkdir -p $W/obj/aidl; find $W/aidl -name '*.cpp' | while read f; do o=$W/obj/aidl/$(echo ${f#$W/aidl/} | tr / _).o; [ -s $o ] || echo "$f $o"; done > $W/todo
xargs -r -P 5 -L 1 -a $W/todo sh -c 'nice -n 10 '"$C/clang++ $f64 $inc"' -c "$0" -o "$1"'
$C/clang++ $f64 $inc -c $P/j3gnss.cpp -o $W/obj/j3gnss.o; $C/clang++ $f64 $inc -DJ3TEST -c $P/j3gnss.cpp -o $W/obj/j3gnss_test.o
so(){ echo $I/$1/$TV"_shared"/$2.so; }
libs="$(so system/core/libcutils/libcutils libcutils) $(so frameworks/native/libs/binder/ndk/libbinder_ndk libbinder_ndk) $(so system/logging/liblog/liblog liblog) $(so prebuilts/clang/host/linux-x86/libc++ libc++) $(so bionic/libc/libc libc) $(so bionic/libm/libm libm) $(so bionic/libdl/libdl libdl)"
for n in j3gnss j3gnss_test; do o=$O/$n; [ $n = j3gnss ] || o=$O/test/$n
 $C/clang++ -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Bdynamic -Wl,--gc-sections -Wl,--no-undefined -Wl,--fix-cortex-a53-843419 -Wl,-z,max-page-size=4096 -Wl,-z,relro -Wl,-z,now -Wl,--as-needed -Wl,-dynamic-linker,/system/bin/linker64 -o $o $crt/crtbegin_dynamic/$TV/crtbegin_dynamic.o $W/obj/$n.o $W/obj/aidl/*.o $libs $rt $uw $crt/crtend_android/$TV/crtend_android.o; $C/llvm-strip $o; done
readelf -d $O/j3gnss | grep NEEDED | sed 's/.*\[//;s/\]//' | tr '\n' ' '; echo; ls -la $O/j3gps $O/j3gnss $R/vendor/bin/gpsfwd $O/test; du -sh $R; echo "BUILD OK"
