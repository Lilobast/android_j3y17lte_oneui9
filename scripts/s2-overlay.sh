#!/bin/bash
# Static overlays that undo the S24 FE's screen shape: no camera hole, no rounded corners. Status bar 24dp: One UI's own height was way too big on this screen (user, 2026-12-26); small text is a matter of Settings > Display > Font size
set -e; T=~/los24; H=$T/out/host/linux-x86; W=~/oneui9/scr/ov; Y=$1; rm -rf $W; mkdir -p $W
K=$T/build/make/target/product/security/testkey; J=$(ls $T/prebuilts/jdk/*/linux-x86/bin/java | tail -1); FW=$Y/framework/framework-res.apk
mk(){ # name target, values.xml body on stdin
 mkdir -p $W/$1/res/values; { echo '<resources>'; cat; echo '</resources>'; } > $W/$1/res/values/values.xml
 echo "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"org.j3.oneui9.$1\" android:versionCode=\"1\" android:versionName=\"1\"><uses-sdk android:minSdkVersion=\"35\" android:targetSdkVersion=\"37\"/><application android:hasCode=\"false\"/><overlay android:targetPackage=\"$2\" ${3:+android:targetName=\"$3\"} android:isStatic=\"true\" android:priority=\"500\"/></manifest>" > $W/$1/AndroidManifest.xml
 $H/bin/aapt2 compile --dir $W/$1/res -o $W/$1/c.zip; $H/bin/aapt2 link --no-resource-removal -o $W/$1/u.apk --manifest $W/$1/AndroidManifest.xml -I $FW $W/$1/c.zip; $H/bin/zipalign -f 4 $W/$1/u.apk $W/$1/a.apk
 mkdir -p $Y/product/overlay/O9$1; $J -jar $H/framework/apksigner.jar sign --key $K.pk8 --cert $K.x509.pem --min-sdk-version 35 --v4-signing-enabled false --out $Y/product/overlay/O9$1/O9$1.apk $W/$1/a.apk; chmod 755 $Y/product/overlay/O9$1; chmod 644 $Y/product/overlay/O9$1/O9$1.apk; }
mkdir -p $W/screen/res/xml; cp /mnt/e/Home/AI/LOS_J3/oneui9/src/power/power_profile.xml $W/screen/res/xml/ # 2400 mAh; the S24 FE's file says 2, which also spoils the battery estimates
mk screen android <<'I'
<string name="config_mainBuiltInDisplayCutout"></string>
<string name="config_mainDisplayShape"></string>
<bool name="config_fillMainBuiltInDisplayCutout">false</bool>
<dimen name="rounded_corner_radius">0px</dimen>
<dimen name="rounded_corner_radius_top">0px</dimen>
<dimen name="rounded_corner_radius_bottom">0px</dimen>
<dimen name="status_bar_height_portrait">24dp</dimen>
<dimen name="status_bar_camera_side_padding">0px</dimen>
<dimen name="status_bar_camera_top_margin">0px</dimen>
<dimen name="status_bar_indicator_corner_padding">16px</dimen>
<bool name="config_showNavigationBar">false</bool>
<!-- no on-screen navigation: for apps that read this value without asking whether a bar is there (the dock is fixed by SupportHardKeyNavigationBar in s2-patch.sh) -->
<dimen name="navigation_bar_height">16dp</dimen>
I
# no setup wizard in the image: without these two, Settings closes itself and quick settings stay shut (GMS=1 has the wizard, which sets them)
[ -n "$GMS" ] && done=false || done=true
mk setup com.android.providers.settings <<I
<bool name="def_device_provisioned">$done</bool>
<bool name="def_user_setup_complete">$done</bool>
<bool name="def_bluetooth_on">false</bool>
<bool name="def_screen_brightness_automatic_mode">false</bool>
I
mk screenui com.android.systemui <<'I'
<bool name="config_enableDisplayCutoutProtection">false</bool>
<bool name="config_enableRoundedCorner">false</bool>
<dimen name="camera_protection_stroke_width">0px</dimen>
<!-- quick settings at the first start: One UI's own list without DeX, Smart View, Quick Share, Link to Windows and others whose apps are not in this image -->
<string name="sec_quick_settings_tiles_default">Wifi,Bluetooth,SoundMode,RotationLock,AirplaneMode,Flashlight,MobileData,Hotspot,BatteryMode,Location,ScreenRecorder,BlueLightFilter,UiModeNight,Dnd,WifiCalling,QRScanner</string>
<!-- notification shade: space below "Notification settings" and "Clear"; 2dp only fits above a navigation bar -->
<dimen name="sec_notification_shelf_text_area_bottom_padding_with_button_nav">14dp</dimen>
I
# no phone calls in this image: Android should not wait for a SIM or a radio
[ -n "$RIL" ] && tel=true || tel=false # RIL=1: image with the modem parts
mk notel android <<I
<bool name="config_voice_capable">$tel</bool>
<bool name="config_sms_capable">$tel</bool>
<bool name="config_mobile_data_capable">$tel</bool>
<string name="config_defaultSms">com.samsung.android.messaging</string>
I
# Wi-Fi: what the J3's radio can do (LineageOS 24's values), not the S24 FE's
mk wifi com.android.wifi.resources WifiCustomization <<'I'
<bool name="config_wifi_connected_mac_randomization_supported">false</bool>
<bool name="config_wifi11axSupportOverride">false</bool>
<bool name="config_wifi5ghzSupport">false</bool>
<bool name="config_wifi6ghzSupport">false</bool>
<bool name="config_wifiSaeH2eSupported">false</bool>
<bool name="config_wifiSaeUpgradeOffloadEnabled">false</bool>
<bool name="config_wifi_background_scan_support">false</bool>
<bool name="config_wifi_fast_bss_transition_enabled">false</bool>
<bool name="config_wifiLinkLayerAllRadiosStatsAggregationEnabled">false</bool>
<bool name="config_wifiDriverSupportedNl80211RegChangedEvent">false</bool>
<bool name="config_wifiBridgedSoftApSupported">false</bool>
<bool name="config_wifiSoftap6ghzSupported">false</bool>
<bool name="config_wifiLocalOnlyHotspot6ghz">false</bool>
<bool name="config_wifi_softap_acs_supported">false</bool>
<bool name="config_wifi_softap_sae_supported">false</bool>
<bool name="config_wifiSoftapOweSupported">false</bool>
<string name="config_wifiSoftap6gChannelList"></string>
<string name="config_wifi_tcp_buffers">524288,1048576,2097152,262144,524288,1048576</string>
I
ls -la $Y/product/overlay/O9*/*.apk
