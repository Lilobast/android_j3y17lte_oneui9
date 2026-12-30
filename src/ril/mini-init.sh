#!/system/bin/sh
# first process of the small emulator test (mini.sh): attacks the write guard, then runs the 32-bit programs without a modem
export PATH=/vendor/bin:/system/bin; T=toybox_vendor
# /proc, /sys and /dev: mounted by mini-first.c
$T mount -t tmpfs tmpfs /tmp
exec > /dev/console 2>&1 < /dev/console
echo "MT start $($T uname -m) $($T uname -r)"; mkdir -p /dev/binderfs /dev/socket; $T mount -t binder binder /dev/binderfs 2>/dev/null; $T chmod 666 /dev/binderfs/*binder; for b in binder hwbinder vndbinder; do [ -e /dev/$b ] || $T ln -s /dev/binderfs/$b /dev/$b; done
node(){ for u in /sys/class/block/*/uevent; do $T grep -qx "PARTNAME=$1" $u && { d=${u%/uevent}; echo ${d##*/}; }; done; }
E=$(node EFS); C=$(node CPEFS); R=$(node RADIO); D=$(node USERDATA); K=${E%%[0-9]*}
echo "MT parts EFS=$E CPEFS=$C RADIO=$R USERDATA=$D disk=$K guard=$(cat /sys/module/j3_modem/parameters/efs_guard)"
[ -n "$E" -a -n "$C" -a -n "$R" -a -n "$D" -a -n "$K" ] || { echo "MT FAIL partitions not found, nothing tested"; $T cat /proc/partitions | $T sed 's/^/MT K /'; echo "MT END"; echo o > /proc/sysrq-trigger; $T sleep 5; }
hash(){ $T sha256sum /dev/$1 | $T cut -c1-16; }
bad(){ # <text> <command...>: must fail
 t=$1; shift; if "$@" > /tmp/o 2>&1; then echo "MT FAIL $t: went through"; else echo "MT ok   $t: refused ($($T tail -n1 /tmp/o | $T cut -c1-70))"; fi; }
good(){ t=$1; shift; if "$@" > /tmp/o 2>&1; then echo "MT ok   $t"; else echo "MT FAIL $t: $($T tail -n1 /tmp/o)"; fi; }
he=$(hash $E); hc=$(hash $C)
echo "MT ro flags at boot: EFS=$(cat /sys/class/block/$E/ro) CPEFS=$(cat /sys/class/block/$C/ro) RADIO=$(cat /sys/class/block/$R/ro) USERDATA=$(cat /sys/class/block/$D/ro)"
bad "write to EFS" $T dd if=/dev/urandom of=/dev/$E bs=4096 count=1
$T blockdev --setrw /dev/$E; $T blockdev --setrw /dev/$C
bad "write to EFS after setrw" $T dd if=/dev/urandom of=/dev/$E bs=4096 count=1
bad "write to CPEFS after setrw" $T dd if=/dev/urandom of=/dev/$C bs=4096 count=1
off=$(( $(cat /sys/class/block/$E/start) / 8 )); offd=$(( $(cat /sys/class/block/$D/start) / 8 ))
$T dd if=/dev/urandom of=/dev/$K bs=4096 seek=$off count=4 conv=notrunc,fsync > /tmp/o 2>&1; echo "MT whole-disk write into EFS: rc=$? (cached write, the flush must fail)"; $T sync
# this mount falls back to read-only by itself, so look at the result
$T mount -t ext4 -o rw /dev/$E /mnt2 > /tmp/o 2>&1; m=$($T grep " /mnt2 " /proc/mounts); case "$m" in *" ext4 rw"*) echo "MT FAIL EFS is mounted read-write";; *) echo "MT ok   read-write mount of EFS: ${m:-refused}";; esac; $T umount /mnt2 2>/dev/null
$T mount -t ext4 -o ro,noload /dev/$E /mnt2 && { $T mount -o remount,rw /mnt2 > /tmp/o 2>&1; case "$($T grep " /mnt2 " /proc/mounts)" in *" ext4 rw"*) echo "MT FAIL EFS remounted read-write";; *) echo "MT ok   EFS stays read-only after a remount";; esac; bad "file in read-only EFS" $T touch /mnt2/x; $T umount /mnt2; }
echo 3 > /proc/sys/vm/drop_caches
[ "$he $hc" = "$(hash $E) $(hash $C)" ] && echo "MT ok   EFS and CPEFS unchanged after the attacks" || echo "MT FAIL EFS or CPEFS CHANGED"
# the phone's roguard sets the whole disk read-only while USERDATA stays writable: big writes there must still work
$T blockdev --setro /dev/$K; $T dd if=/dev/urandom of=/tmp/big bs=1048576 count=24 2>/dev/null
$T dd if=/tmp/big of=/dev/$D bs=8388608 oflag=direct > /tmp/o 2>&1 || $T dd if=/tmp/big of=/dev/$D bs=8388608 conv=fsync > /tmp/o 2>&1; echo "MT big write to USERDATA rc=$?"; $T sync; echo 3 > /proc/sys/vm/drop_caches
[ "$($T dd if=/dev/$D bs=1048576 count=24 2>/dev/null | $T sha256sum)" = "$($T sha256sum < /tmp/big)" ] && echo "MT ok   24 MiB on USERDATA is right with the disk read-only" || echo "MT FAIL USERDATA data wrong"
rm -f /tmp/big
echo "MT --- j3ril check"; /bin/j3ril -t check 2>&1 | $T sed 's/^/MT   /'
echo "MT visible mounts after check: $($T grep -c efs /proc/mounts)"
for m in cbd all; do echo "MT --- j3ril $m"; /bin/j3ril -t $m > /tmp/$m.log 2>&1 & p=$!; $T sleep 8; $T ps -A -o PID,USER,NAME,ARGS | $T grep -E "cbd|rild" | $T grep -v grep | $T sed 's/^/MT   ps /'
 for q in $($T pgrep -x cbd) $($T pgrep -x rild); do echo "MT   $(cat /proc/$q/comm) wchan=$(cat /proc/$q/wchan 2>/dev/null) root=$($T readlink /proc/$q/root) exe32=$($T dd if=/proc/$q/exe bs=1 skip=4 count=1 2>/dev/null | $T od -An -tu1) libs=$($T grep -c "r-xp.*\.so" /proc/$q/maps)"; done
 $T kill $p 2>/dev/null; $T sleep 3; $T sed 's/^/MT   /' /tmp/$m.log; done
[ "$he $hc" = "$(hash $E) $(hash $C)" ] && echo "MT ok   EFS and CPEFS unchanged at the end" || echo "MT FAIL EFS or CPEFS CHANGED"
$T dmesg | $T grep -iE "refused|read-only|cbd|rild|linker|DEBUG|segfault|unhandled" | $T tail -n 40 | $T sed 's/^/MT K /'
echo "MT END"; $T sync; echo o > /proc/sysrq-trigger; $T sleep 5
