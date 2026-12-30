# test15 in the emulator: does the first start install the camera app, is storage.xml text
rr(){ echo "R $*"; }
echo m3test > /sys/power/wake_lock
late(){ local p=$(pidof -s system_server); (export $(tr '\0' '\n' < /proc/$p/environ | grep -E '^(PATH|ANDROID_[A-Z0-9_]*|BOOTCLASSPATH|DEX2OATBOOTCLASSPATH|SYSTEMSERVERCLASSPATH|STANDALONE_SYSTEMSERVER_JARS|EXTERNAL_STORAGE|ASEC_MOUNTPOINT)='); exec nsenter -t $p -m -- "$@"); }
n=0; while [ "$(getprop sys.boot_completed)" != 1 ] && [ $n -lt 1500 ]; do sleep 3; n=$((n+3)); done; rr "boot_completed=$(getprop sys.boot_completed) after $(cut -d' ' -f1 /proc/uptime) s"
rr "scanned at boot: $(late pm path org.lineageos.aperture)"
n=0; while [ ! -e /data/misc/o9apps.done ] && [ $n -lt 420 ]; do sleep 5; n=$((n+5)); done
rr "mark $(cat /data/misc/o9apps.done 2>&1), package: $(late pm path org.lineageos.aperture)"; rr "kernel log: $(dmesg | grep 'camera app' | tail -1)"
rr "storage.xml: $(head -c 40 /data/system/storage.xml)"
rr "opens photos: $(late cmd package resolve-activity --brief -a android.media.action.STILL_IMAGE_CAMERA | tail -1)"
rr "crashes: $(ls /data/tombstones 2>/dev/null | wc -l)"; rr "init errors: $(dmesg | grep -iE 'init:.*o9apps' | tail -3)"
sync; echo "M3 END"
