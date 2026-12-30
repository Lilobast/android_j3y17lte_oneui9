#!/bin/bash
# the HAL on the PC (x86, address + thread checks): host.sh [address|thread]
set -e; H=$(dirname "$(readlink -f "$0")"); S=$H/..; X=${1:-address}; O=~/oneui9/agents/cam/pc-host-$X; mkdir -p $O; cd ~/los24; L=$PWD; J=external/libjpeg-turbo
CC=$L/prebuilts/clang/host/linux-x86/clang-r596125/bin
INC="-I $H -I $S -I $S/inc -I hardware/libhardware/include_all -I hardware/libhardware/include -I system/core/libcutils/include -I system/logging/liblog/include -I system/media/camera/include -I system/media/private/camera/include -I system/core/libsystem/include -I system/core/include -I hardware/samsung_slsi-linaro/exynos/include -I $J"
if [ ! -s $O/libjpeg.a ]; then for f in jsimd_none.c $(sed -n '/^ *srcs: \[/,/\]/p;/arch: {/q' $J/Android.bp | grep -o '"j[a-z0-9_]*\.c"' | tr -d '"'); do $CC/clang -O1 -w -DNO_GETENV -I $J -c $J/$f -o $O/$f.o & done; wait; ls $O/*.c.o | wc -l; ar rcs $O/libjpeg.a $O/j*.c.o; fi
F="-g -O1 -fsanitize=$X -fno-omit-frame-pointer -Wno-everything"; P=()
$CC/clang $F $INC -DANDROID_LOG_STUB -c system/media/camera/src/camera_metadata.c -o $O/meta.o & P+=($!)
for f in module device characteristics rawsource pipeline testpattern jpeg host/hosttest ${EXTRA}; do $CC/clang++ $F -std=gnu++20 -include array $INC -c $S/$f.cpp -o $O/$(basename $f).oo & P+=($!); done; for p in ${P[@]}; do wait $p; done
$CC/clang++ $F -o $O/hosttest $O/*.oo $O/meta.o $O/libjpeg.a -lpthread $LINK
cd $O; export ASAN_OPTIONS=detect_leaks=0 ASAN_SYMBOLIZER_PATH=$CC/llvm-symbolizer TSAN_OPTIONS="external_symbolizer_path=$CC/llvm-symbolizer"; timeout 80 ./hosttest $ARGS 2>&1 | tail -${N:-60}
