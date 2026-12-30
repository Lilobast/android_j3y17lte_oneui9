#!/bin/bash
# 64-bit build of LOS 24's audio HAL, TFA9896 amplifier and their libraries (LOS 24 builds them 32-bit only).
# Reads ~/los24, writes ~/oneui9/sound/{audio.primary,audio_amplifier}.universal7570.so + libtfa98xx_oss.so
T=~/los24; C=$T/prebuilts/clang/host/linux-x86/clang-r596125; O=$T/out/target/product/j3y17lte/system/vendor/lib64; W=~/oneui9/sound; S=/mnt/e/Home/AI/LOS_J3/oneui9
H=$T/device/samsung/j3y17lte/hardware; A=$H/audio-hal-samsung-hardware; F=$H/tfa98xx; P=$T/device/samsung/j3y17lte/libvndsecril-client; I=$T/out/soong/.intermediates/bionic/libc
rm -rf $W; mkdir -p $W/o; cd $W
# silence_size=UINT_MAX ("always") needs our kernel (src/kernel-pcm-silence.py): others answer EINVAL to a 64-bit program and nothing plays. Never set it to 0: crunchy sound when an app is late
cp -rL $A $W/hal-src; A=$W/hal-src
[ "$(cat $A/audio_hw.c $A/audio_hw_def.h | grep -c 'silence_size = UINT_MAX,')" = 2 ] && grep -q 'j3: UINT_MAX' ~/oneui9/kernel/all/sound/core/pcm_native.c || { echo "FAILED silence_size"; exit 1; }
# fast output: 4 buffers of 256 frames instead of 2 (21 ms instead of 10.7). Only system, key and notification sounds use it; helps when the processor is busy (to be measured)
sed -i 's/^#define PLAYBACK_PERIOD_COUNT 2$/#define PLAYBACK_PERIOD_COUNT 4/' $A/audio_hw.h; [ "$(grep -c '^#define PLAYBACK_PERIOD_COUNT 4$' $A/audio_hw.h)" = 1 ] || { echo "FAILED sound buffers"; exit 1; }
python3 -I $S/src/sound-resync.py $A/audio_hw.c || { echo "FAILED resync"; exit 1; }
crt(){ find $I -maxdepth 4 -path "*arm64*" -name "$1.o" | head -1; }; CB=$(crt crtbegin_so); CE=$(crt crtend_so)
libc=$(ls $I/libc/android_arm64*shared*/libc.so 2>/dev/null | head -1); L=$T/out/soong/.intermediates/bionic
[ -f "$CB" -a -f "$CE" -a -f "$libc" ] || { echo "missing crt/libc: $CB $CE $libc"; exit 1; }
B="--target=aarch64-linux-android35 -march=armv8-a -mcpu=cortex-a53 -O2 -fPIC -nostdlibinc -fstack-protector-strong -D_FORTIFY_SOURCE=2 -D__ANDROID_VENDOR__ -D__ANDROID_VNDK__ -DANDROID -D_GNU_SOURCE -DPREPROCESSING_ENABLED -DSUPPORT_SPKAMP -DTFA_MODEL_9896 -Wall -Werror=int-to-pointer-cast -Werror=pointer-to-int-cast -Werror=int-conversion -Werror=format -Wno-unused-parameter -Wno-macro-redefined -Wno-unused-function"
X="-isystem $C/android_libc++/platform/aarch64/include/c++/v1 -isystem $C/include/c++/v1"
SI="-isystem $T/bionic/libc/include -isystem $T/bionic/libc/kernel/uapi/asm-arm64 -isystem $T/bionic/libc/kernel/uapi -isystem $T/bionic/libc/kernel/android/uapi"
AI="-I$A/include -I$A -I$T/external/tinyalsa/include -I$T/external/tinycompress/include -I$T/hardware/libhardware/include -I$T/hardware/samsung/audio -I$T/hardware/ril/include -I$P -I$T/system/media/audio_utils/include -I$T/system/media/audio_route/include -I$T/system/media/audio_effects/include -I$T/system/media/audio/include -I$T/system/core/libcutils/include -I$T/system/core/libutils/include -I$T/system/core/libutils/binder/include -I$T/system/logging/liblog/include -I$T/system/core/libsystem/include -I$T/system/core/libprocessgroup/include"
FI="-I$F -I$F/tfa/inc -I$F/tfa/linux-user-inc -I$F/tfa/src -I$F/utl/inc -I$F/hal/inc -I$F/hal/src -I$F/hal/src/lxScribo -I$F/srv/inc -I$F/srv/src/iniFile -I$F/app/climax/src/cli -I$T/system/core/libcutils/include -I$T/system/core/libutils/include -I$T/system/logging/liblog/include"
cc(){ # group flags files...
 g=$1; f=$2; shift 2; mkdir -p o/$g; for s in "$@"; do ( $C/bin/clang $B $f $SI -c $s -o o/$g/$(basename $s | tr . _).o 2> o/$g/$(basename $s).log || echo "FAILED $s" ) & done; wait; }
cc hal "$AI" $A/{audience,audio_hw,compress_offload,ril_interface,voice}.c
cc hal "$AI -I$T/external/expat/expat/lib" $T/system/media/audio_route/audio_route.c $T/external/tinycompress/{compress,utils,compress_hw,compress_plugin,snd_utils}.c
cc hal "-I$T/external/expat -I$T/external/expat/expat/lib -DHAVE_EXPAT_CONFIG_H -DXML_POOR_ENTROPY -Wno-unused-variable" $T/external/expat/expat/lib/{xmlparse,xmlrole,xmltok}.c
rm -f o/hal/secril_*.o; if [ -n "$RIL" ]; then cc hal "$AI" $S/src/ril/secril_client64.c # RIL=1: calls get their volume and route from rild
else $C/bin/clang++ $B -std=c++20 -fno-rtti -fno-exceptions $X $AI $SI -c $S/src/secril_stub.cpp -o o/hal/secril_stub.o || echo "FAILED stub"; fi
cc amp "$AI $FI -I$H/amplifier/include" $H/amplifier/tfa9896/{amplifier,tfa}.c
TS=$(sed -n '/LOCAL_SRC_FILES/,/^$/p' $F/Android.mk | grep -oE '[a-zA-Z0-9_/]+\.c' | grep -vE 'climax|scribosrv' | sort -u | sed "s#^#$F/#")
cc tfa "$FI -D__ANDROID__ -DTFA_DEBUG -DLXSCRIBO -DHAL_SYSFS -DI2C_FORCE -Wno-unreachable-code-loop-increment" $TS
ln1(){ # out objs libs
 o=$1; shift; $C/bin/ld.lld -shared -m aarch64linux -z max-page-size=4096 -z now -z relro --hash-style=gnu --no-undefined --as-needed --gc-sections -soname $o -o $o $CB "$@" $L/libc/libc/$(basename $(dirname $libc))/libc.so $(ls $L/libm/libm/android_arm64*shared*/libm.so | head -1) $(ls $L/libdl/libdl/android_arm64*shared*/libdl.so | head -1) $(ls $C/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a | head -1) $CE || echo "LINK FAILED $o"; $C/bin/llvm-strip $o; }
LL=$(find $T/out/soong/.intermediates/system/logging/liblog/liblog -maxdepth 2 -path "*arm64*shared*" -name liblog.so | head -1)
ln1 libtfa98xx_oss.so o/tfa/*.o $LL $O/libcutils.so
ln1 audio_amplifier.universal7570.so o/amp/*.o ./libtfa98xx_oss.so $LL $O/libcutils.so $O/libhardware.so $O/libtinyalsa.so
ln1 audio.primary.universal7570.so o/hal/*.o $LL $O/libcutils.so $O/libaudioutils.so $O/libhardware.so $O/libtinyalsa.so
echo "== warnings"; grep -hE "warning:|error:" o/*/*.log | sed "s#$T/##" | sort | uniq -c | sort -rn | head -40
ls -la *.so; for f in *.so; do echo "$f: $(readelf -d $f | grep -oE '\[lib[^]]*' | tr -d '[' | tr '\n' ' ')"; done; nm -D audio.primary.universal7570.so | grep HMI; nm -D audio_amplifier.universal7570.so | grep HMI
