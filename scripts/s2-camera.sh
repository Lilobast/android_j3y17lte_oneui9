#!/bin/bash
# s2-camera.sh <root/system>: camera library (torch as before; pictures only with the camera kernel, j3_camera=1, or the test picture), the stock firmware it
# needs, recording sizes and two test programs. Without the camera kernel nothing changes: opening a camera is refused, the torch works. Call after s2-hw.sh.
# The firmware is Samsung's: local images only, never publish.
set -e; Y=$1; V=$Y/vendor; S=/mnt/e/Home/AI/LOS_J3/oneui9/src/camera; O=~/oneui9/agents/cam/hal; F=~/los24-ref/vendor-18.1-j3y17lte/proprietary/vendor/firmware
[ -d $V/etc ] && [ -s $O/camera.universal7570.so ] && [ -z "$(find $S/hal -maxdepth 1 \( -name '*.cpp' -o -name '*.h' \) ! -name ndktest.cpp -newer $O/camera.universal7570.so)" ] || { echo "s2-camera: library missing or older than its source (src/camera/hal/build.sh)"; exit 1; }
put(){ cp --remove-destination $1 $V/$2; chmod $3 $V/$2; }
put $O/camera.universal7570.so lib64/hw/camera.universal7570.so 644; put $O/j3cam-test bin/j3cam-test 755; cp --remove-destination $O/j3cam-ndk $Y/bin/j3cam-ndk; chmod 755 $Y/bin/j3cam-ndk; rm -f $V/bin/j3cam-ndk # needs libcamera2ndk.so, which programs in /vendor can't load
[ $(stat -c %s $F/fimc_is_lib.bin) = 3209406 ] && [ $(stat -c %s $F/setfile_3l2.bin) = 410168 ] && [ $(stat -c %s $F/setfile_5e3.bin) = 572440 ]
for f in fimc_is_lib.bin setfile_3l2.bin setfile_5e3.bin; do put $F/$f firmware/$f 644; done
put $S/o9apps.sh bin/o9apps.sh 755
put $S/files/media_profiles_V1_0.xml etc/media_profiles_V1_0.xml 644
u=$(mktemp); cp $V/etc/ueventd.rc $u; for n in 110 170; do grep -q "^/dev/video$n " $u || echo "/dev/video$n             0660   system     camera" >> $u; done; put $u etc/ueventd.rc 644; rm $u
# camera app: LineageOS's Aperture from the LOS 24 build (Samsung's own needs their camera service); front camera feature
A=~/los24/out/target/product/j3y17lte/system/product/app/Aperture/Aperture.apk; [ -s $A ]; mkdir -p $Y/product/app/Aperture; cp --remove-destination $A $Y/product/app/Aperture/; chmod 755 $Y/product/app/Aperture; chmod 644 $Y/product/app/Aperture/Aperture.apk
put ~/los24/frameworks/native/data/etc/android.hardware.camera.front.xml etc/permissions/android.hardware.camera.front.xml 644
echo "camera files installed"
