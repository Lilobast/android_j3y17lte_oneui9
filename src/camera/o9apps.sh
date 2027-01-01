#!/system/bin/sh
# Speeds of 27 December 2026 (user's yes, for their own J3 and for the test build): CPU 1430 always, 1586 with bursts of 1690 while cool, memory 830 instead of 666 MHz. After the start, so they can't get in its way.
# The kernel refuses what this chip's own table has no safe voltage for. Off by hand (TWRP or root): touch /data/misc/o9cpu.off (everything), o9turbo.off, o9mem.off
# Safety for other chips: a phone that goes down twice in a row within 10 minutes after the speeds went on stays at stock speeds; back on: delete /data/misc/o9speed.bad
# Once per start of the phone: a restart of the interface alone sends "boot completed" again and was counted as a crash (stock speeds for good after the third one, 1 January 2027)
[ "$(getprop logd.logpersistd.enable)" = true ] && exit 0
C=/sys/module/j3_cpufreq/parameters/stock_max; Y=/data/misc/o9speed.try; n=$(cat $Y 2>/dev/null); n=${n:-0}; [ "$n" -ge 2 ] && { echo "$(date)" > /data/misc/o9speed.bad; rm -f $Y; sync; }
if [ -e /data/misc/o9speed.bad ]; then echo "oneui9: stock speeds, this phone went down twice with the higher ones" > /dev/kmsg
elif [ ! -e /data/misc/o9cpu.off ] && [ -e $C ]; then echo $((n+1)) > $Y; sync; ( sleep 600; rm -f $Y ) & echo 1 > $C
 T=/sys/module/j3_cpufreq/parameters/turbo; [ -e /data/misc/o9turbo.off ] || [ ! -e $T ] || echo 1 > $T
 M8=/sys/module/j3_memfast/parameters/on; [ -e /data/misc/o9mem.off ] || [ ! -e $M8 ] || echo 1 > $M8
 echo "oneui9: CPU 1430 MHz $(cat $C), turbo $(cat $T), fast memory $(cat $M8)" > /dev/kmsg; fi
# System UI's main and drawing threads get the priority the home screen has (-10): at every pull of the shade they waited about 20 ms for a core. New pid = again.
( o=; while :; do n=$(pidof com.android.systemui); if [ -n "$n" ] && [ "$n" != "$o" ]; then sleep 3; k=0; for t in /proc/$n/task/*; do case "$(cat $t/comm 2>/dev/null)" in *systemui|RenderThread) renice -n -10 -p ${t##*/} > /dev/null 2>&1 && k=$((k+1));; esac; done; o=$n; echo "oneui9: System UI priority, $k threads" > /dev/kmsg; fi; sleep 120; done ) &
# Developer options: its "Store logger data" entry looks for this value, normally set by a debugging tool we don't have. Without it Settings runs in circles
# from the first visit of that page until it is closed for good: 40 % of the CPU, 4-8 fps less everywhere (measured 30 December 2026).
setprop logd.logpersistd.enable true; echo "oneui9: logpersistd.enable $(getprop logd.logpersistd.enable)" > /dev/kmsg
# USB debugging question: asked while the phone starts or is locked, or lost when USB changes to file transfer at the unlock, it never came again until the user revoked
# all authorizations. No PC allowed yet: start adbd once more 15 s after the unlock, then the PC asks again. Not when a PC is allowed already.
( K=/data/misc/adb/adb_keys; while [ "$(getprop sys.usb.scrlck_stat)" != ul ]; do [ -s $K ] && exit; sleep 5; done; sleep 15; [ -s $K ] || { setprop ctl.restart adbd; echo "oneui9: adbd asked again" > /dev/kmsg; } ) &
# Once per data partition: the camera app. Samsung's package manager passes over the copy in /system/product/app without a word, installing it works.
# Afterwards it is a normal app that can be removed; the mark keeps it from coming back.
M=/data/misc/o9apps.done; A=/system/product/app/Aperture/Aperture.apk; P=org.lineageos.aperture
# Once: file transfer over USB as soon as the phone is unlocked (Samsung's own "Default USB configuration"). Its start value is charging only. The user can change it.
U=/data/misc/o9usb.done; [ -e $U ] || { sleep 10; svc usb setScreenUnlockedFunctions mtp > /dev/null 2>&1 && echo 1 > $U; echo "oneui9: USB default $([ -e $U ] && echo set || echo NOT set)" > /dev/kmsg; }
[ -e $M ] || [ ! -s $A ] && { wait; exit 0; }
sleep 20 # after the busy start
pm path $P > /dev/null 2>&1 || pm install -S $(stat -c %s $A) < $A > /dev/null 2>&1
if pm path $P > /dev/null 2>&1; then echo 1 > $M; r=installed; else r="NOT installed"; fi
echo "oneui9: camera app $r" > /dev/kmsg
wait
