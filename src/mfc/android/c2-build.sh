# WSL, main session only (writes in ~/los24): builds the MFC codec service from the existing build graph, no Soong/Kati. usage: c2-build.sh dry | build
# NOT RUN YET. Afterwards the patched sources stay in external/v4l2_codec2 (not part of the ROM image: no PRODUCT_PACKAGES entry)
set -e; C=/mnt/e/Home/AI/LOS_J3/los24/work/phase6/mfc; F=$(find /mnt/e/Home/AI/LOS_J3/los24 -maxdepth 4 -name release24-fast.sh | head -1); O=$C/android/out
I=out/soong/.intermediates/external/v4l2_codec2; A=android_vendor_arm64_armv8-a_cortex-a53; S=android.hardware.media.c2-service-v4l2
T="$I/service/$S/$A/$S"; for l in v4l2/libv4l2_codec2_v4l2 components/libv4l2_codec2_components common/libv4l2_codec2_common plugin_store/libc2plugin_store; do T="$T $I/$l/${A}_shared/$(basename $l).so"; done
cd ~/los24; pgrep -x "siso|ckati|soong_build" >/dev/null && { echo "another build is running"; exit 1; }
[ "$1" = build ] && python3 -I $C/android/patch-c2.py external/v4l2_codec2
# same sandbox and environment as the ROM build, other targets
sed -n '/^R=\$PWD/,/^ --config_repo_dir/p' $F | sed 's# bacon -f # $TARGETS -f #' > /tmp/c2-run.sh; grep -q TARGETS /tmp/c2-run.sh; mkdir -p out/soong/.temp; TARGETS="$T"; . /tmp/c2-run.sh
if [ "$1" != build ]; then run -n | tail -3; exit; fi
run | tail -5; mkdir -p $O; cp $T $O/
# every vendor library the service needs; which of them the phone already has: compare with /vendor/lib64 and /system/lib64
for f in $T; do prebuilts/clang/host/linux-x86/llvm-binutils-stable/llvm-readelf -d $f | grep NEEDED | sed 's/.*\[\(.*\)\]/\1/'; done | sort -u > $O/needed.txt; cat $O/needed.txt
