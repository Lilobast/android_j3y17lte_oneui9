#!/bin/bash
# build.sh: the graphics allocator of the LineageOS 24 vendor, built with its own compile commands (read from the finished build plan) into ~/oneui9/gralloc.
# orig/ = unchanged source, must have the same program code as the image's file; new/ = with patch.py
set -e; export LC_ALL=C; W=~/oneui9/gralloc; T=~/los24; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/gralloc; S=hardware/samsung_slsi-linaro/exynos/gralloc
O=out/target/product/j3y17lte/obj/SHARED_LIBRARIES/gralloc.exynos7570_intermediates; REF=~/oneui9/vendor-src/lib64/hw/gralloc.exynos7570.so; mkdir -p $W; cd $T
if [ ! -s $W/plan.txt ]; then f=$(ls -S out/build-lineage_j3y17lte*.ninja | head -1); r=$(grep -a "^build $O/[a-z_]*\.o:\|^build $O/LINKED/" $f | grep -oE ': rule[0-9]+' | tr -d ': ' | paste -sd'|'); grep -aE -A5 "^rule ($r)$" $f | grep -a "^ command" | sed 's/^ command = //' > $W/plan.txt; fi
[ $(wc -l < $W/plan.txt) = 5 ]
one(){ d=$W/$1; rm -rf $d; mkdir -p $d/LINKED $d/src; cp $S/*.cpp $S/*.h $d/src/; x=""; l=""
 [ $1 = new ] && { python3 -I $P/patch.py $d/src/gralloc.cpp; python3 -I $P/yuvheap.py $d/src/gralloc.cpp; python3 -I $P/yuvoffsets.py $d/src/mapper.cpp; x="-Isystem/libhwbinder/include -Isystem/libhidl/base/include -Isystem/libhidl/transport/include"; l=$(ls -d out/soong/.intermediates/system/libhidl/libhidlbase/android_vendor_arm64*shared*/libhidlbase.so | grep -v lto | head -1); }
 sed "s#$O#$d#g; s#$S/\([a-z_]*\.cpp\)#$d/src/\1#g; s#clang++ #clang++ $x #; s#\$\$#\$#g" $W/plan.txt > $d/run.txt
 grep -v LINKED $d/run.txt | while read -r c; do echo "$c"; done > $d/cc.sh; grep LINKED $d/run.txt | sed "s# -o $d/LINKED# $l -o $d/LINKED#" > $d/ld.sh
 while read -r c; do bash -c "$c" & done < $d/cc.sh; wait; bash $d/ld.sh; prebuilts/clang/host/linux-x86/clang-r596125/bin/llvm-strip --strip-all -o $d/gralloc.exynos7570.so $d/LINKED/gralloc.exynos7570.so; }
one orig; one new; D=prebuilts/clang/host/linux-x86/clang-r596125/bin/llvm-objcopy
for x in $REF $W/orig/gralloc.exynos7570.so; do $D -O binary --only-section=.text $x $W/t.bin; sha256sum < $W/t.bin; done
ls -la $REF $W/*/gralloc.exynos7570.so; readelf -d $W/new/gralloc.exynos7570.so | grep NEEDED | grep -oE '\[.*'| tr '\n' ' '
