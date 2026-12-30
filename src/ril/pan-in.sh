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
late settings put system screen_off_timeout 1800000; 
sleep 5; late input swipe 360 1150 360 250 250
mkdir -p /data/local/tmp/out; chmod 777 /data/local/tmp/out; O=/data/local/tmp/out
# quick panel: same scenes on every build, pictures for a comparison
late svc power stayon true; late settings put global window_animation_scale 1; late settings put system time_12_24 24; sleep 100; late wm dismiss-keyguard; late input keyevent HOME; sleep 40
late cmd statusbar expand-settings; sleep 90; late cmd statusbar collapse; sleep 15 # loads it once
P(){ late screencap -p > $O/$1.png; echo "R shot $1 $(stat -c %s $O/$1.png) up $(cut -d. -f1 /proc/uptime)"; }
late cmd statusbar expand-settings; sleep 40; P rest; sleep 3; P rest2
late input motionevent DOWN 360 1000; for y in 900 750 600; do late input motionevent MOVE 360 $y; sleep 1; done; sleep 8; P up600; late input motionevent UP 360 600; sleep 25; P afterup
late input motionevent DOWN 360 300; for y in 400 600 900; do late input motionevent MOVE 360 $y; sleep 1; done; sleep 8; P down900; late input motionevent UP 360 900; sleep 25; P afterdown
late cmd statusbar collapse; sleep 20
late input motionevent DOWN 660 4; for y in 60 160 300; do late input motionevent MOVE 660 $y; sleep 1; done; sleep 10; P open300; for y in 450 600; do late input motionevent MOVE 660 $y; sleep 1; done; sleep 10; P open600; late input motionevent MOVE 660 900; sleep 10; P open900; late input motionevent UP 660 900; sleep 30; P opened
late dumpsys gfxinfo com.android.systemui > $O/gfx.txt; late dumpsys SurfaceFlinger > $O/sf.txt; grep -hE "J3Fade|Layers Total|Total frames" $O/gfx.txt | s
late dumpsys activity processes 2>/dev/null | grep -c systemui | s; died end 20; logcat -b all -d | grep -iE "FadeMask|J3Fade|VerifyError|IllegalState.*(Render|record)|AndroidRuntime.*systemui|FATAL EXCEPTION" | tail -12 | cut -c1-220 | s
grep -E "SystemUI.(odex|art)" /proc/$(pidof com.android.systemui)/maps | head -3 | cut -c1-140 | s
touch /dev/m3stop; (cd $O; chmod a+r *; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; sync; echo "M3 END"; sleep 20; setprop sys.powerctl reboot
