# runs as root inside the emulated One UI (m3boot.sh): waits for the start, then runs the command files I send through the console (pan-send.sh), as root, until "stop"
s(){ sed 's/^/R /'; }
echo m3test > /sys/power/wake_lock
for t in RILJ SEM_RILJ j3radio fakeradio UiccController UiccProfile UiccSlot GsmCdmaPhone SST-0 GsmCdmaCallTracker GsmInboundSmsHandler GsmSMSDispatcher SubscriptionManagerService InboundSmsHandler SatsService j3cam CameraService CameraProviderManager; do setprop log.tag.$t V; done
# programs that need the finished system (ART): this shell comes from the early start and sees the early /apex only
late(){ local p=$(pidof -s system_server); (export $(tr '\0' '\n' < /proc/$p/environ | grep -E '^(PATH|ANDROID_[A-Z0-9_]*|BOOTCLASSPATH|DEX2OATBOOTCLASSPATH|SYSTEMSERVERCLASSPATH|STANDALONE_SYSTEMSERVER_JARS|EXTERNAL_STORAGE|ASEC_MOUNTPOINT)='); exec nsenter -t $p -m -- "$@"); }
died(){ echo "R == processes that ended until here ($1, up $(cut -d. -f1 /proc/uptime))"; logcat -b events -d | grep -E "am_(proc_died|kill|crash|anr|low_memory)" | grep -E "am_low|am_crash|am_anr|phone|systemui|launcher|settings|persist" | sed 's/^[0-9-]* //' | cut -c1-230 | tail -${2:-12} | s; logcat -b all -d | gzip -9 > /cache/m3log.gz; }
echo "R wait $(cut -d. -f1 /proc/uptime)"; until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 3; done; echo "R booted at $(cut -d. -f1 /proc/uptime)"
O=/data/local/tmp/out; Q=/data/local/tmp/q; mkdir -p $O $Q; chmod 777 $O $Q
late settings put system screen_off_timeout 1800000; late svc power stayon true; late settings put system time_12_24 24
P(){ late screencap -p > $O/$1.png; echo "R shot $1 $(md5sum < $O/$1.png | cut -c1-8) up $(cut -d. -f1 /proc/uptime)"; }
get(){ echo "R FILE $1 BEGIN"; base64 -w 200 $O/$1 | sed 's/^/R64 /'; echo "R FILE $1 END"; }
echo "R READY up $(cut -d. -f1 /proc/uptime)"
while [ ! -e $Q/stop ]; do for f in $Q/*.go; do [ -e $f ] || continue; n=${f##*/}; echo "R RUN $n"; . ${f%.go}.sh 2>&1; echo "R DONE $n up $(cut -d. -f1 /proc/uptime)"; rm -f $f; done; sleep 1; done
touch /dev/m3stop; (cd $O; chmod a+r *; tar czf /cache/m3out.tgz .); logcat -b all -d | gzip -9 > /cache/m3log.gz; sync; echo "M3 END"; sleep 5; setprop sys.powerctl reboot
