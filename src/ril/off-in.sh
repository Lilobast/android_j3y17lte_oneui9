# final image, all switches off: starts, nothing crashes, no telephony, Settings and the camera app open, restart works
s(){ sed 's/^/R /'; }; echo m3test > /sys/power/wake_lock
late(){ local p=$(pidof -s system_server); (export $(tr '\0' '\n' < /proc/$p/environ | grep -E '^(PATH|ANDROID_[A-Z0-9_]*|BOOTCLASSPATH|DEX2OATBOOTCLASSPATH|SYSTEMSERVERCLASSPATH|STANDALONE_SYSTEMSERVER_JARS|EXTERNAL_STORAGE|ASEC_MOUNTPOINT)='); exec nsenter -t $p -m -- "$@"); }
until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 5; done; echo "R booted at $(cut -d. -f1 /proc/uptime)"; sleep 60; O=/data/local/tmp/out; mkdir -p $O; chmod 777 $O
getprop | grep -E "noril|j3ril|j3.ril|gsm.version" | s; pm list features | grep -E "telephony|camera" | s; ps -A -o PID,NAME | grep -E "phone$|j3|rild|cbd|systemui|system_server|aperture" | s; pm path org.lineageos.aperture | s
late input keyevent WAKEUP; late input swipe 360 1150 360 250 250; sleep 10; late screencap -p > $O/home.png; late am start -a android.settings.SETTINGS 2>&1 | s; sleep 45; dumpsys window | grep mCurrentFocus | s; late screencap -p > $O/settings.png
late am start -n org.lineageos.aperture/.CameraLauncher 2>&1 | s; sleep 45; dumpsys window | grep mCurrentFocus | s; late screencap -p > $O/cam.png
echo "R == crashes"; logcat -b crash -d | grep -E "Process:|>>>|Abort|FATAL" | sort | uniq -c | cut -c1-200 | head -20 | s; logcat -b events -d | grep -E "am_crash|am_anr" | cut -c1-200 | tail -10 | s
(cd $O; chmod a+r *; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; sync; echo "M3 END"; late svc power reboot; sleep 60; setprop sys.powerctl reboot
