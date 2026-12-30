#!/system/bin/sh
export PATH=/vendor/bin:/system/bin; T=toybox_vendor
$T mount -t tmpfs tmpfs /tmp; $T mount -t tmpfs tmpfs /data
exec > /dev/console 2>&1 < /dev/console
echo "MT start $($T uname -r)"; $T mkdir -p /dev/binderfs /dev/socket; $T mount -t binder binder /dev/binderfs 2>/dev/null; $T chmod 666 /dev/binderfs/*binder; for b in binder hwbinder vndbinder; do [ -e /dev/$b ] || $T ln -s /dev/binderfs/$b /dev/$b; done
echo "MT driver switch: $(cat /sys/module/j3_gnss/parameters/on 2>&1)"
p(){ $T sed "s/^/MT   /"; }
echo "MT --- without driver option: must refuse or work, never crash"; /bin/j3gps check 2>&1 | p
echo "MT --- real library alone"; /system/bin/sh -c "$T chroot /vendor/gps32 /vendor/bin/gpsfwd -t" 2>&1 | p
echo "MT --- real gpsd and library, no GNSS hardware"
/bin/j3gnss_test > /tmp/real.txt 2>&1 & s=$!
/bin/j3gps -t run > /tmp/j.txt 2>&1 & j=$!; $T sleep 12
$T ps -A -o PID,USER,NAME,ARGS | $T grep -E "gpsd|gpsfwd" | $T grep -v grep | p
for q in $($T pgrep gpsd) $($T pgrep gpsfwd); do echo "MT   $(cat /proc/$q/comm): $(cat /proc/$q/wchan) $($T grep -E '^(Uid|CapEff|VmRSS|Threads)' /proc/$q/status | $T tr '\n\t' '  ')"; done
echo "MT   guard mapped: $($T grep -c libgpsguard /proc/$($T pgrep gpsd | $T head -n 1)/maps)"; $T cat /proc/net/unix | $T grep -E "GNSS|j3g" | p
$T sleep 24; $T kill $j; $T sleep 3; $T cat /tmp/j.txt | p; $T cat /tmp/real.txt; $T ls -laR /data | $T tail -n 20 | p; $T kill $s 2>/dev/null
echo "MT left over: $($T pgrep gpsd) $($T pgrep gpsfwd)"
echo "MT --- whole chain with the fake library"
/bin/j3gnss_test > /tmp/fake.txt 2>&1 & s=$!; $T sleep 1; /bin/j3gps -r /vendor/gps32f -t run > /tmp/j2.txt 2>&1 & j=$!; wait $s; echo "MT test ended: $?"; $T sleep 2; $T cat /tmp/fake.txt; $T cat /tmp/j2.txt | p
echo "MT left over: $($T pgrep gpsd) $($T pgrep gpsfwd) $($T pgrep j3gps)"
$T dmesg | $T grep -iE "j3gps|gnss|segfault|unhandled|linker|avc" | $T tail -n 25 | p
echo "MT --- live.sh"; $T mkdir -p /data/local/tmp
$T cp -a /live/j3gps /data/local/tmp/; export J3T=-t; for x in check "gpsd 6" "fix 6" off; do echo "MT == live.sh $x"; /system/bin/sh /data/local/tmp/j3gps/live.sh $x 2>&1 | p; done
echo "MT left over: $($T pgrep gpsd) $($T pgrep gpsfwd) $($T pgrep j3gps)"; echo "MT END"; echo o > /proc/sysrq-trigger; $T sleep 5
