#!/bin/bash
# rawsource.cpp on the PC: raw.sh  (exposure loop, colours, order of the driver calls, pictures ~/oneui9/agents/cam/host/raw-*.jpg)
set -e; H=$(dirname "$(readlink -f "$0")"); S=$H/..; O=${OUT:-~/oneui9/agents/cam/host}; mkdir -p $O; cd ~/los24; L=$PWD; J=external/libjpeg-turbo; CC=$L/prebuilts/clang/host/linux-x86/clang-r596125/bin
[ -s ~/oneui9/agents/cam/pc-host-address/libjpeg.a ] || { echo "run host.sh first"; exit 1; }
INC="-I $H -I $S -I $S/inc -I hardware/libhardware/include_all -I hardware/libhardware/include -I system/core/libcutils/include -I system/logging/liblog/include -I system/media/camera/include -I system/media/private/camera/include -I system/core/libsystem/include -I system/core/include -I $J"
W=; for f in access open close mmap munmap poll ioctl; do W="$W -Wl,--wrap=$f"; done
F="-g -O2 -fsanitize=address -fno-omit-frame-pointer -Wno-everything"
for f in rawsource pipeline jpeg host/rawtest host/halftest host/focustest host/fakeraw; do $CC/clang++ $F -std=gnu++20 -include array $INC -c $S/$f.cpp -o $O/$(basename $f).oo & P="$P $!"; done; for p in $P; do wait $p; done; P=
for t in focustest halftest rawtest; do $CC/clang++ $F -o $O/$t $O/{rawsource,pipeline,jpeg,fakeraw,$t}.oo ~/oneui9/agents/cam/pc-host-address/libjpeg.a -lpthread $W & P="$P $!"; done; for p in $P; do wait $p; done; cd $O; export ASAN_OPTIONS=detect_leaks=0; ./halftest; ./focustest > focus.txt & for i in 0 1 2 3; do timeout 60 ./rawtest $i > raw$i.txt & done; wait; cat raw?.txt; tail -2 focus.txt
