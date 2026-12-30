#!/bin/bash
# s2-smooth9.sh <vendor dir> <ramdisk fstab>: smoothness settings of test9, applied after the pinned files (which carry test7's values)
set -e; V=$1; F=$2
sed -i -E '/^(ro\.hardware\.vulkan|ro\.opengles\.version|ro\.zygote\.disable_gl_preload|debug\.sf\.(late|early|earlyGl)\..*|debug\.sf\.use_phase_offsets_as_durations|debug\.sf\.enable_transaction_tracing|debug\.stagefright\.c2inputsurface)=/d' $V/build.prop
cat >> $V/build.prop <<'I'
# test9, smoothness. No Vulkan: the T720 has none, and apps that found the software one (SwiftShader) drew on the processor.
# GLES 2.0 is what Mesa really offers on the T720; with 3.1 apps asked for contexts that don't exist.
ro.opengles.version=131072
# ro.zygote.disable_gl_preload is left out on purpose: the 18 MB graphics driver is loaded once in zygote instead of in every app
# SurfaceFlinger starts 20 ms before the refresh instead of 16.7 (LineageOS 24: 8 % instead of 16 % late frames when apps open)
debug.sf.use_phase_offsets_as_durations=1
debug.sf.late.sf.duration=20000000
debug.sf.late.app.duration=16666666
debug.sf.early.sf.duration=25000000
debug.sf.early.app.duration=16666666
debug.sf.earlyGl.sf.duration=25000000
debug.sf.earlyGl.app.duration=16666666
# the S24 FE's own setting (its vendor files): video from a surface (screen recorder, video calls) without the old OMX service, which we only have in 32 bit
debug.stagefright.c2inputsurface=-1
# sound of the media volume slider, like the S24 FE
ro.config.media_sound=Media_preview_Over_the_horizon.ogg
# no permanent recording of every window change (Samsung's setting for its 4 GB phones)
debug.sf.enable_transaction_tracing=false
I
rm -f $V/etc/permissions/android.hardware.opengles.aep.xml
# no trim command to the storage chip at each delete (stalls); Android trims at night while charging
for f in $V/etc/fstab.samsungexynos7570 $F; do
  sed -E '/\s\/(data|cache)\s/ s/,discard//' $f > $F.tmp; cp --remove-destination $F.tmp $f; rm $F.tmp
  [ $(grep -v '^#' $f | grep -c discard) = 0 ]; [ $(grep -cE '^/dev/block.*\s/data\s' $f) = 2 ]
done
# snapshots of recent apps and icons stay out of the 96 MB display memory (src/gralloc); the rest of the allocator is the same program code as before
G=~/oneui9/gralloc; [ "$(sha256sum < $V/lib64/hw/gralloc.exynos7570.so)" = "$(sha256sum < ~/oneui9/vendor-src/lib64/hw/gralloc.exynos7570.so)" ]
# test24: LineageOS 24 changed its source (offset fix), so "same program code as orig" can't hold any more: exactly the file that was tested on the phone (video pictures outside the pool too, src/gralloc/yuvheap.py)
[ "$(sha256sum < $G/new/gralloc.exynos7570.so)" = "7a249abb2b14d2ea3fda344b35ea5a357a5aae9fca51da428b0f88d93bc426a4  -" ]
[ $G/new/src/gralloc.cpp -nt $(dirname "$(readlink -f "$0")")/../src/gralloc/patch.py ]
cp --remove-destination $G/new/gralloc.exynos7570.so $V/lib64/hw/gralloc.exynos7570.so; chmod 644 $V/lib64/hw/gralloc.exynos7570.so
