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
sleep 60; look first; n=0; until [ "$(getprop gsm.sim.state)" = LOADED ] || [ $n -gt 60 ]; do sleep 10; n=$((n+1)); done; look later; sleep 120
thr(){ kill -3 $(pidof com.android.phone); sleep 8; ls -t /data/anr | head -1 | while read f; do cp /data/anr/$f $O/threads-$1.txt; done; }
echo "R == can this device call?"; for x in config_voice_capable config_sms_capable; do echo "$x: $(late cmd overlay lookup android android:bool/$x 2>&1 | tail -1)"; done | s; late cmd overlay list 2>/dev/null | grep -i -E "notel" | s; dumpsys package org.j3.oneui9.notel | grep -E "path|codePath|overlay|ERROR" | head -5 | s
echo "R == incoming call"; late input swipe 360 1150 360 250 250; kill -10 $(pidof fake_radio); for i in $(seq 40); do sleep 5; dumpsys telephony.registry | grep -q "mCallState=1" && { echo "R ringing after $((i*5)) s"; for w in $(seq 50); do sleep 5; dumpsys window | grep mCurrentFocus | grep -q incallui && break; done; sleep 15; break; }; done; dumpsys telecom | grep -E "State: |RINGING|InCallController|DefaultDialer|defaultDialer" | head -12 | cut -c1-200 | s; dumpsys telephony.registry | grep -E "mCallState=|mCallIncoming" | s; thr ring; sleep 5; dumpsys window | grep mCurrentFocus | s; late screencap -p > /data/local/tmp/out/call.png
late input keyevent CALL; sleep 60; echo "after answering:" | s; dumpsys telephony.registry | grep -E "mCallState=" | s; late screencap -p > /data/local/tmp/out/call2.png; late input keyevent ENDCALL; sleep 45; echo "after hanging up:" | s; dumpsys telephony.registry | grep -E "mCallState=" | s; logcat -b radio -d | grep -E "UNSOL_(RESPONSE_CALL|CALL_RING)|CURRENT_CALLS \{\[|ANSWER|HANGUP" | tail -8 | cut -c1-200 | s
echo "R == incoming SMS"; kill -12 $(pidof fake_radio); sleep 100; late content query --uri content://sms/inbox --projection address:body 2>&1 | head -4 | s; logcat -b radio -d | grep -iE "UNSOL_.*NEW_SMS|InboundSms|ACKNOWLEDGE" | tail -6 | cut -c1-200 | s
thr sms; logcat -b all -d > $O/part.txt; grep -E "ANR in|Reason: |am_anr|am_proc_died|am_kill|Killing|FATAL" $O/part.txt | grep -iE "phone|ANR|Reason|FATAL" | cut -c1-260 | tail -20 | s
grep -E "SmsHandler|SmsStorage|sms_received|SMS_DELIVER|SmsReceiver|SmsProvider|SmsRole|messaging" $O/part.txt | sed 's/^[0-9-]* //' | cut -c1-230 | tail -30 | s; dumpsys role 2>/dev/null | grep -A4 -iE "ROLE_SMS|role.SMS|role.DIALER" | head -14 | s
cp /data/anr/* $O/; rm $O/part.txt; died calls
touch /dev/m3stop; (cd $O; chmod a+r *; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; sync; echo "M3 END"; late svc power reboot; sleep 60; setprop sys.powerctl reboot
