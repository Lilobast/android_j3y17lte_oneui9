#!/bin/bash
# s2-vendor.sh: frozen copy of the LOS 24 vendor folder in ~/oneui9/vendor-src, so another session's new build never changes our image unnoticed.
# Without its modem parts (they start by themselves, use EFS and declare calls; ours are separate and off, src/ril). Renew only on purpose: delete the folder, run, compare the new image with the last one.
set -e; D=~/oneui9/vendor-src; L=~/los24/out/target/product/j3y17lte/system/vendor; [ -d $D ] && exit 0
rm -rf $D.new; cp -a $L $D.new; cd $D.new
rm -f bin/cbd bin/j3-ril-prep.sh bin/hw/rild18 bin/hw/rild bin/hw/android.hardware.radio-service.compat etc/init/{j3-ril,radio-compat,rild}.rc etc/vintf/manifest/radio-compat.xml etc/permissions/android.hardware.telephony.*.xml lib64/android.hardware.radio*.so lib64/hw/android.hardware.radio*.so; rm -rf lib/ril18
sed -i '/j3\.ril/d; /^# Radio (radio\/)/d' build.prop
! grep -rliE "rild18|cpboot-daemon|j3\.ril|hardware\.radio" bin etc build.prop odm | grep -vE "selinux|file_contexts" || { echo "s2-vendor: modem parts left"; exit 1; }
cd ..; mv $D.new $D; (cd $D; find . -type f -print0 | sort -z | xargs -0 sha256sum) > $D.sha256; echo "vendor frozen: $(wc -l < $D.sha256) files"
