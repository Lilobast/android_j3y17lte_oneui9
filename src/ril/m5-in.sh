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
mkdir -p /data/local/tmp/out; chmod 777 /data/local/tmp/out; O=/data/local/tmp/out
# phone process: every change with the time, the reason and the threads of a hanging one (/data/anr)
( o=; while [ ! -e /dev/m3stop ]; do p=$(pidof com.android.phone); [ "$p" = "$o" ] || { echo "R phone process '$o' -> '$p' at $(cut -d. -f1 /proc/uptime), load $(cut -d' ' -f1-3 /proc/loadavg)"; o=$p; }; sleep 5; done ) &
look first; n=0; until [ "$(getprop gsm.sim.state)" = LOADED ] || [ $n -gt 60 ]; do sleep 5; n=$((n+1)); done; look later
# warm: a cold start of these takes minutes here and is not what this test asks about
late am start -a android.intent.action.DIAL > /dev/null; sleep 60; late am start -n com.samsung.android.messaging/com.android.mms.ui.ConversationComposer > /dev/null; sleep 90; late input keyevent HOME; sleep 20
up(){ cut -d. -f1 /proc/uptime; }; st(){ dumpsys telephony.registry | grep -oE "mCallState=[0-9]" | sort | tail -1; }
echo "R == incoming SMS (up $(up))"; kill -12 $(pidof fake_radio); for i in $(seq 42); do sleep 10; o=$(late content query --uri content://sms --projection address:body:type:date 2>&1 | head -4); case "$o" in Row*) echo "R SMS stored after $((i*10)) s"; break;; esac; done; echo "$o" | s
late am start -n com.samsung.android.messaging/com.android.mms.ui.ConversationComposer > /dev/null; sleep 40; late screencap -p > $O/sms.png; late input keyevent HOME; sleep 10
for try in 1 2; do echo "R == incoming call $try (up $(up)), phone process $(pidof com.android.phone)"; kill -10 $(pidof fake_radio)
 n=0; until st | grep -q 1 || [ $n -gt 90 ]; do sleep 2; n=$((n+1)); done; echo "R ringing: $(st) after about $((n*2)) s"
 for w in $(seq 60); do dumpsys telecom | grep -qE "state=RINGING|State: RINGING" && break; sleep 2; done; sleep 15; late screencap -p > $O/ring$try.png & dumpsys window | grep mCurrentFocus | s
 echo "R answer pressed (up $(up)), phone process $(pidof com.android.phone)"; late input keyevent CALL
 n=0; until st | grep -q 2 || [ $n -gt 60 ]; do sleep 3; n=$((n+1)); [ $n = 20 ] && { echo "R answering by telecom command"; late cmd telecom 2>&1 | grep -i -E "answer|accept" | s; late input keyevent HEADSETHOOK; }; done; echo "R after answering: $(st), about $((n*3)) s"
 st | grep -q 2 && { sleep 25; late screencap -p > $O/talk$try.png; late input keyevent ENDCALL; n=0; until st | grep -q 0 || [ $n -gt 60 ]; do sleep 3; n=$((n+1)); done; echo "R after hanging up: $(st), about $((n*3)) s"; }
 logcat -b radio -d | grep -E "> (ANSWER|HANGUP)|< (ANSWER|HANGUP)|CURRENT_CALLS \{\[|acceptCall|REQUEST_ANSWER" | tail -6 | cut -c1-200 | s; st | grep -q 0 && break; done
late input keyevent HOME; logcat -b events -d | grep -E "am_(proc_died|crash|anr)" | grep -E "phone|incallui|messaging|dialer" | cut -c1-200 | tail | s; dumpsys role 2>/dev/null | grep -A4 -iE "role.SMS|role.DIALER" | head -10 | s
touch /dev/m3stop; (cd $O; chmod a+r *; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; sync; echo "M3 END"; sleep 20; setprop sys.powerctl reboot
