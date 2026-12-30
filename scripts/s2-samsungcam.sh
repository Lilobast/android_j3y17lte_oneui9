#!/bin/bash
# s2-samsungcam.sh <root/system>: Samsung's camera, gallery and video player (user, 2026-12-25), with settings for the J3's cameras (src/samsungcam).
# The camera app draws the preview through the camera driver, not by hand (src/samsungcam/halpreview.py, logs-phone/run13/scapk.sh). Call after s2-camera.sh and before the dexopt step.
# Samsung's files: local images only, never publish.
set -e; Y=$1; V=$Y/vendor; S=/mnt/e/Home/AI/LOS_J3/oneui9; D=~/oneui9/s24fe/fs/system/system; A=~/oneui9/scr/scp/SamsungCamera.apk; O=~/oneui9/scr/scam-orig
[ -d $V/etc ] && [ -s $A ] && [ -s $D/cameradata/camera-feature.xml ]
[ "$(sha256sum < $D/priv-app/SamsungCamera/SamsungCamera.apk)" = "$(sha256sum < ~/oneui9/scr/scp/in.apk)" ] || { echo "s2-samsungcam: the patched app was made from another one"; exit 1; }
for a in SamsungCamera SamsungGallery2018 SamsungVideoPlayer; do rm -rf $Y/priv-app/$a; mkdir -p $Y/priv-app/$a; cp $D/priv-app/$a/$a.apk $Y/priv-app/$a/; [ ! -s $D/priv-app/$a/$a.apk.prof ] || cp $D/priv-app/$a/$a.apk.prof $Y/priv-app/$a/; done
for a in SamsungGallery2018 SamsungVideoPlayer; do cp -r $D/priv-app/$a/oat $Y/priv-app/$a/; done   # compiled code of the unchanged apps
cp $A $Y/priv-app/SamsungCamera/SamsungCamera.apk
# compiled again (logs-phone/run13/camdex.sh): Samsung's own compiled code still has the old constructor in it and fits the APK's checksum, so it must not go in
X=~/oneui9/agents/cam/samsung/out; mkdir -p $Y/priv-app/SamsungCamera/oat/arm64
for e in odex vdex art; do [ -s $X/SamsungCamera.$e ] && [ $X/SamsungCamera.$e -nt $A ] || { echo "s2-samsungcam: compiled camera app missing or older than the app (camdex.sh)"; exit 1; }; cp $X/SamsungCamera.$e $Y/priv-app/SamsungCamera/oat/arm64/; done
rm -rf $Y/cameradata; cp -r $D/cameradata $Y/cameradata; rm -rf $Y/cameradata/{singletake,portrait_data}
python3 -I $S/src/samsungcam/feature.py $D/cameradata/camera-feature.xml > $Y/cameradata/camera-feature.xml
f=$(mktemp); python3 -I $S/src/samsungcam/floating.py $Y/etc/floating_feature.xml > $f; cp --remove-destination $f $Y/etc/floating_feature.xml; rm $f
for x in $Y/cameradata/camera-feature.xml $Y/etc/floating_feature.xml; do python3 -I -c 'import sys,xml.dom.minidom as m; m.parse(sys.argv[1])' $x; done
n=0; for l in $D/lib64/*.camera.samsung.so; do cp --remove-destination $l $Y/lib64/; n=$((n+1)); done; [ $n = 82 ]
chmod -R u=rwX,go=rX $Y/cameradata $Y/priv-app/{SamsungCamera,SamsungGallery2018,SamsungVideoPlayer} $Y/etc/floating_feature.xml; chmod 644 $Y/lib64/*.camera.samsung.so
# debug.j3cam.full=1 is set in s2-patch.sh after the pinned vendor files: written here it was overwritten (test22's first build)
echo "Samsung camera, gallery and video player installed ($n libraries)"
