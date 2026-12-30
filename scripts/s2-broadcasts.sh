#!/bin/bash
# Empty app that only declares the protected broadcasts of the Samsung apps we removed (list: scripts/s2-broadcasts.txt).
# Without them Android rejects receivers registered by Samsung code that is still there (Telecom killed system_server).
set -e; T=~/los24; H=$T/out/host/linux-x86; W=~/oneui9/scr/bc; rm -rf $W; mkdir -p $W; S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts
{ echo '<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.j3.oneui9.broadcasts" android:versionCode="1" android:versionName="1">'
  echo '<uses-sdk android:minSdkVersion="35" android:targetSdkVersion="37"/>'
  tr -d '\r' < $S/s2-broadcasts.txt | grep . | sed 's#.*#<protected-broadcast android:name="&"/>#'; echo '<application android:hasCode="false" android:label="One UI 9 broadcasts"/></manifest>'; } > $W/AndroidManifest.xml
fw=$(ls ~/oneui9/build/root/system/framework/framework-res.apk); $H/bin/aapt2 link -o $W/u.apk --manifest $W/AndroidManifest.xml -I $fw
K=$T/build/make/target/product/security/testkey; J=$(ls $T/prebuilts/jdk/*/linux-x86/bin/java | tail -1)
$J -jar $H/framework/apksigner.jar sign --key $K.pk8 --cert $K.x509.pem --min-sdk-version 35 --out ~/oneui9/O9Broadcasts.apk $W/u.apk; ls -la ~/oneui9/O9Broadcasts.apk
$H/bin/aapt2 dump xmltree --file AndroidManifest.xml ~/oneui9/O9Broadcasts.apk | grep -c protected-broadcast
