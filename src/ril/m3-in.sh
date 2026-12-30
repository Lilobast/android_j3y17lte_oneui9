# runs as root inside the emulated One UI (m3boot.sh): waits for the start, then looks at what the phone side made of the fake radio
s(){ sed 's/^/R /'; }
echo m3test > /sys/power/wake_lock
for t in RILJ SEM_RILJ j3radio fakeradio UiccController UiccProfile UiccSlot GsmCdmaPhone SST-0 GsmCdmaCallTracker GsmInboundSmsHandler GsmSMSDispatcher SubscriptionManagerService InboundSmsHandler SatsService j3cam CameraService CameraProviderManager; do setprop log.tag.$t V; done
# programs that need the finished system (ART): this shell comes from the early start and sees the early /apex only
late(){ local p=$(pidof -s system_server); (export $(tr '\0' '\n' < /proc/$p/environ | grep -E '^(PATH|ANDROID_[A-Z0-9_]*|BOOTCLASSPATH|DEX2OATBOOTCLASSPATH|SYSTEMSERVERCLASSPATH|STANDALONE_SYSTEMSERVER_JARS|EXTERNAL_STORAGE|ASEC_MOUNTPOINT)='); exec nsenter -t $p -m -- "$@"); }
died(){ echo "R == processes that ended until here ($1, up $(cut -d. -f1 /proc/uptime))"; logcat -b events -d | grep -E "am_(proc_died|kill|crash|anr|low_memory)" | grep -E "am_low|am_crash|am_anr|phone|systemui|launcher|settings|persist" | sed 's/^[0-9-]* //' | cut -c1-230 | tail -${2:-12} | s; logcat -b all -d | gzip -9 > /cache/m3log.gz; }
echo "R wait $(cut -d. -f1 /proc/uptime)"; until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 5; done; echo "R booted at $(cut -d. -f1 /proc/uptime)"
look(){ echo "R == $1 (up $(cut -d. -f1 /proc/uptime))"; getprop | grep -E "^\[(gsm\.|gsm.sim|ril\.|ro.radio|ro.boot.j3ril|init.svc.(fake_radio|j3radio|hwservicemanager|ril))" | grep -viE "serial|imei" | s
 dumpsys telephony.registry 2>/dev/null | grep -E "mServiceState=|mSignalStrength=|mCallState=|mDataConnectionState=" | cut -c1-420 | s; ps -A -o PID,STIME,NAME | grep -E "phone$|j3radio|fake_radio|ims|telecom" | s; }
service list 2>/dev/null | grep -iE "radio|isub|phone" | s; dumpsys package features 2>/dev/null | grep telephony | s; pm list features | grep telephony | s; mount | grep j3ril | s
# screen on and unlocked the whole time (the lock screen switches it off after 5 s: no recorder, no usage lists)
late settings put system screen_off_timeout 1800000; ( while [ ! -e /dev/m3stop ]; do late input keyevent WAKEUP; sleep 4; done ) > /dev/null 2>&1 &
sleep 5; late input swipe 360 1150 360 250 250
sleep 60; look first; n=0; until [ "$(getprop gsm.sim.state)" = LOADED ] || [ $n -gt 60 ]; do sleep 10; n=$((n+1)); done; look later
echo "R == memory (up $(cut -d. -f1 /proc/uptime))"; grep -oE "cgroup.memory=[a-z]*" /proc/cmdline | s; cat /sys/fs/cgroup/cgroup.controllers /sys/fs/cgroup/cgroup.subtree_control | tr '\n' ';' | s; grep memory /proc/cgroups | s
find /sys/fs/cgroup -name memory.current | wc -l | sed 's/^/memory groups: /' | s; grep -E "^(MemTotal|MemFree|MemAvailable|Cached|AnonPages|Slab|SReclaimable|SUnreclaim|KernelStack|PageTables|SwapFree|SwapTotal)" /proc/meminfo | tr -s ' ' | tr '\n' ';' | s; echo "$(ps -A | wc -l) processes" | s
dumpsys isub 2>/dev/null | grep -iE "active|SubscriptionInfo|carrierName" | cut -c1-300 | head -8 | s
mkdir -p /data/local/tmp/out; chmod 777 /data/local/tmp/out
( echo "R == checks of test10"; dmesg | grep -E "oneui9: (nohal|root helper|[0-9]+ KB)" | cut -c1-140; logcat -d | grep -E "start. Return|Waited one second|FATAL EXCEPTION|ANR in" | sed "s/^[0-9: .-]*//" | cut -c1-110 | sort | uniq -c | sort -rn | head -14; dumpsys package com.android.systemui | grep -E "versionName|codePath|status=" | head -4 ) 2>&1 | s
service list | grep -E "engmode|vaultkeeper|rtts" | s
( cat /vendor/etc/vintf/manifest.xml /vendor/etc/vintf/manifest/*.xml | sed "s/></>\n</g" | awk -F"[<>]" "/<name>/{n=\$3} /<fqname>/{if (\$3 !~ /@/) print n\".\"\$3}" | sort -u > /data/local/tmp/out/declared.txt; service list > /data/local/tmp/out/services-list.txt; wc -l < /data/local/tmp/out/declared.txt; while read x; do grep -qF "$x:" /data/local/tmp/out/services-list.txt || echo "declared, not running: $x"; done < /data/local/tmp/out/declared.txt; getprop | grep -E "^.init.svc.*(restarting|stopped)" | grep -vE "boot|early|setup|post|init_|trace|derive" | tr "\n" " " | cut -c1-900 ) 2>&1 | s
died start
logcat -b events -d | grep am_wtf | sed 's/^[0-9: .-]*//' | sed -E 's/[0-9]{3,}/N/g' | cut -c1-200 | sort | uniq -c | sort -rn | head -8 | s
echo "phone process $(pidof -s com.android.phone)" | s; n=0; until [ "$(getprop gsm.sim.state)" = LOADED ] || [ $n -gt 30 ]; do sleep 10; n=$((n+1)); done; sleep 30
echo "R == incoming call"; late input swipe 360 1150 360 250 250; kill -10 $(pidof fake_radio); for i in 1 2 3 4 5 6 7 8 9 10; do sleep 5; dumpsys telephony.registry | grep -q "mCallState=1" && break; done; dumpsys telephony.registry | grep -E "mCallState=|mCallIncoming" | s; sleep 10; dumpsys window | grep mCurrentFocus | s; late screencap -p > /data/local/tmp/out/call.png
late input keyevent CALL; sleep 12; echo "after answering:" | s; dumpsys telephony.registry | grep -E "mCallState=" | s; late screencap -p > /data/local/tmp/out/call2.png; late input keyevent ENDCALL; sleep 10; echo "after hanging up:" | s; dumpsys telephony.registry | grep -E "mCallState=" | s; logcat -b radio -d | grep -E "UNSOL_(RESPONSE_CALL|CALL_RING)|CURRENT_CALLS \{\[|ANSWER|HANGUP" | tail -8 | cut -c1-200 | s
echo "R == incoming SMS"; kill -12 $(pidof fake_radio); sleep 40; late content query --uri content://sms/inbox --projection address:body 2>&1 | head -4 | s; logcat -b radio -d | grep -iE "UNSOL_.*NEW_SMS|InboundSms|ACKNOWLEDGE" | tail -6 | cut -c1-200 | s
echo "R == subscription"; sub=$(late content query --uri content://telephony/siminfo --projection _id:display_name:mcc:mnc 2>&1 | s | tee /dev/console | grep -oE "_id=[0-9]+" | head -1 | cut -d= -f2)
# service call isms 5 <sub> <package> <tag> <to> <centre> <text> <2 intents> <save> <id>: the package must fit the user, so only the shell user can send (worked in m12)
echo "R == phone log"; logcat -b all -d | grep -E " (RILJ|SEM_RILJ|j3radio|fakeradio|UiccController|UiccProfile) *:" | grep -E "ICC_STATUS|seh |iccIO|error|SMS|CALL|sendSms|RADIO_POWER|onGetIcc|card" | sed 's/^[0-9-]* //' | cut -c1-190 | head -60 | s
ls -la /data/misc/.socket_stream | s; logcat -d | grep -c "SatsService" | sed 's/^/SatsService lines: /' | s
died "call and SMS"
O=/data/local/tmp/out; U=/apex/com.android.media.swcodec/lib64/libui.so; rec(){ [ -n "$3" ] && setprop debug.stagefright.c2inputsurface -- $3; echo "recorder $1, setting $(getprop debug.stagefright.c2inputsurface), codec process $(pidof media.swcodec)" | s; late timeout 100 screenrecord --size 360x640 --bit-rate 1000000 --time-limit ${2:-6} $O/rec-$1.mp4 2>&1 | tail -3 | s; echo "codec process after it $(pidof media.swcodec), file $(stat -c %s $O/rec-$1.mp4)" | s; }
echo "R == screen recorder"; grep -c libui-swcodec /proc/mounts | s; rec now 6
[ -e /system/etc/o9-libui-swcodec.so ] || { cp /cache/libui-swcodec.so /dev/libui-swcodec.so; chmod 644 /dev/libui-swcodec.so; for p in 1 $(pidof -s system_server); do nsenter -t $p -m -- mount --bind /dev/libui-swcodec.so $U; done; stop media.swcodec; sleep 1; start media.swcodec; sleep 4; nsenter -t 1 -m -- sha256sum $U | s; rec patched 6; rec patched0 6 0; setprop debug.stagefright.c2inputsurface -- -1; }
logcat -b all -d | grep -E "swcodec|gralloc|Gralloc|mapper|GraphicBufferMapper|GraphicBufferSource|CCodec|C2" | grep -E " [WEF] |mapper|missing" | sed 's/^[0-9: .-]*//' | cut -c1-220 | sort | uniq -c | sort -rn | head -25 | s; cp /linkerconfig/com.android.media.swcodec/ld.config.txt $O/swcodec-ld.txt; cat /proc/$(pidof -s media.swcodec)/status | grep -E "Seccomp|Name" | tr '\n' ' ' | s
echo "R == use the interface"; for r in 1 2; do late cmd statusbar expand-notifications; sleep 6; late cmd statusbar expand-settings; sleep 6; late cmd statusbar collapse; late am start -a android.settings.SETTINGS 2>&1 | tail -1 | s; sleep 14; for y in 1 2 3; do late input swipe 360 1000 360 300 300; sleep 3; done
 late input keyevent APP_SWITCH; sleep 8; late input keyevent HOME; sleep 6; late input swipe 600 700 100 700 200; sleep 4; done; ps -A -o PID,NAME | grep -E "systemui|settings|launcher" | s
ls -la /data/misc/profiles/cur/0/com.android.systemui /data/misc/profiles/cur/0/com.android.settings /data/misc/profiles/ref/com.android.systemui 2>&1 | s; getprop | grep -E "usejitprof|jitinit|minimal_boot|dalvik.vm.ps-" | s
echo "R == usage lists"; for p in com.android.systemui com.sec.android.app.launcher com.android.settings com.samsung.android.app.aodservice; do x=$(pidof $p) && kill -10 $x; done; sleep 45
mkdir -p /cache/prof; for p in /data/misc/profiles/cur/0/*/*.prof; do [ -s $p ] && cp $p /cache/prof/$(basename $(dirname $p))-$(basename $p); done; (cd /cache; tar czf m3prof.tgz prof; ls prof | wc -l) | s
died recorder,interface
cat > /data/local/tmp/cam.sh <<'CAM'
cmd flashlight 2>&1 | head -3; setprop debug.j3cam.test 1; pkill -f camera.provider; sleep 25; for i in 0 1; do mkdir -p /data/local/tmp/out/cam$i; timeout 220 /system/bin/j3cam-ndk $i /data/local/tmp/out/cam$i 90 21 2>&1 | tail -12 | cut -c1-120; done; ls -la /data/local/tmp/out/cam*; setprop debug.j3cam.test ""; pkill -f camera.provider; cd /data/local/tmp/out; for i in 0 1; do for f in cam$i/*; do mv $f cam$i-$(basename $f); done; rmdir cam$i; done; chmod a+r *
CAM
late timeout 480 sh /data/local/tmp/cam.sh 2>&1 | s; (cd /data/local/tmp/out; tar czf /cache/m3out.tgz .)
died camera
echo "R == Samsung's own programs (no modem in the emulator, so they must stop or wait, never crash the phone side)"; stop j3radio; stop fake_radio; sleep 3
for m in check all; do setprop vendor.j3.ril $m; sleep 25; echo "$m: state $(getprop vendor.j3.ril.state)" | s; done; ps -A -o PID,USER,STIME,NAME | grep -E "cbd|rild|j3ril" | s
logcat -b all -d | grep -E " (rild|RILD|RILC|RIL|cbd|libc|DEBUG|linker) *:|j3ril" | sed 's/^[0-9: .-]*//' | cut -c1-170 | uniq | tail -45 | s; dmesg | grep -E "j3ril|refused|cbd" | tail -25 | cut -c1-170 | s; setprop vendor.j3.ril off; sleep 5; echo "off: state $(getprop vendor.j3.ril.state), left: $(pgrep -x cbd) $(pgrep -x rild)" | s
died "Samsung programs"
echo "R == crashes"; logcat -b crash -d | grep -E "Process:|FATAL|Exception|Abort message|>>>" | cut -c1-220 | sort | uniq -c | sort -rn | head -25 | s
echo "R == waits"; logcat -d | grep -iE "waited one second for|Could not get|not declared|ISehRadio|SecRil|vendor.samsung.hardware.radio" | sed 's/^[0-9: .-]*//' | cut -c1-200 | sort | uniq -c | sort -rn | head -30 | s
echo "R == radio log"; logcat -b radio -d | grep -E " [EW] " | sed 's/^[0-9: .-]*//' | cut -c1-200 | sort | uniq -c | sort -rn | head -40 | s
touch /dev/m3stop; (cd /data/local/tmp/out; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; ls -la /cache/m3log.gz | s; sync; echo "M3 END"; late svc power reboot; sleep 5; setprop sys.powerctl reboot
