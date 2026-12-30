#!/system/bin/sh
# live.sh: GPS test on the phone without a new image, as root, from /data/local/tmp/j3gps (unpacked gps-live.tar). One stage at a time, in this order:
#   check        looks only
#   driver       stage 1: j3_gnss.on=1, the GNSS memory window is written into the PMU. GNSS core stays off. Not undone before a restart
#   gpsd [s]     stage 2: Samsung's gpsd loads the firmware and starts the GNSS core for s seconds (default 20), then puts it into reset
#   fix [s]      stage 3: asks for a position like Android does, for s seconds (default 180); outdoors or at a window
#   off          ends everything and puts the GNSS core into reset
# Android itself doesn't see this GPS (that needs an image with integrate.sh). A restart brings everything back to normal. Copy off log/ after each stage.
D=/data/local/tmp/j3gps; cd $D || exit 1; mkdir -p log; L=log/$1-$(date +%H%M%S).txt
[ "$(id -u)" = 0 ] || { echo "needs root"; exit 1; }
[ "$(getenforce)" = Enforcing ] && echo "note: SELinux is enforcing, programs from /data may be refused"
off(){ pkill -TERM -x j3gnss_test; pkill -TERM -x j3gps; i=0; while pidof j3gps gpsd gpsfwd > /dev/null && [ $i -lt 5 ]; do sleep 1; i=$((i+1)); done; pidof j3gps gpsd gpsfwd > /dev/null && echo "still running: $(pidof j3gps gpsd gpsfwd)" || echo "all off"; }
info(){ echo "== $1, up $(cut -d' ' -f1 /proc/uptime) s"; echo "switch $(cat /sys/module/j3_gnss/parameters/on 2>&1), device $(cat /sys/class/misc/gnss_ipc/dev 2>/dev/null), USB $(cat /sys/class/udc/*/state 2>/dev/null)"
  grep -iE "gnss|kepler|mcu_ipc|10570000" /proc/interrupts; grep -iE "gnss" /proc/iomem; ps -A -o PID,USER,PCPU,RSS,NAME | grep -E "gpsd|gpsfwd|j3g"; dmesg | grep -iE "gnss|j3gps|kepler|mcu_ipc|syscon" | tail -n ${2:-25}; }
case $1 in
check|driver) { ./j3gps $J3T -r $D/gps32 $1 2>&1; info after 30; } | tee $L;;
gpsd) { info before 3; ./j3gps $J3T -r $D/gps32 gpsd 2>&1 & p=$!; i=0; while [ $i -lt ${2:-20} ] && kill -0 $p 2>/dev/null; do sleep 1; i=$((i+1)); [ $((i%5)) = 0 ] && { sync; info "after $i s" 6; }; done; ls -la /data/vendor/gps; off; wait $p; info end 40; logcat -d -t 300 2>/dev/null | grep -iE "gps|gnss|sll|kepler" | tail -n 60; } 2>&1 | tee $L;;
fix) { info before 3; ./j3gnss_test ${2:-180} 2>&1 & t=$!; sleep 1; ./j3gps $J3T -r $D/gps32 run 2>&1 & p=$!; wait $t; off; wait $p; info end 40; logcat -d -t 500 2>/dev/null | grep -iE "gps|gnss|sll|kepler" | tail -n 80; } 2>&1 | tee $L;;
off) off;;
*) sed -n 2,9p $0;;
esac
