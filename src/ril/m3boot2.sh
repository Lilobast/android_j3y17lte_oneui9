#!/bin/bash
# X="..." adds kernel options, N=name uses another result folder.
# m3boot.sh [system image]: test 2, full One UI boot in the emulator with the fake radio and the adapter (~15-20 min, 1.8 GB). Needs the main
# session's OK. Run as: flock ~/oneui9/scr/emu.lock bash m3boot.sh. Reads the main session's emulator files, writes only ~/oneui9/agents/ril/m3emu
P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; S=~/oneui9/agents/smooth/emu; A=~/oneui9/agents/ril/${N:-m3emu}; I=${1:-~/oneui9/agents/ril/system.img}; [ -s $I ] || { echo "no image"; exit 1; }
rm -rf $A; mkdir -p $A; D=$A/disk.img; cp --sparse=always ~/oneui9/emupack/disk.img $D; dd if=$I of=$D bs=1M seek=41 conv=notrunc status=none
C=$((5523456*512)); debugfs -R "dump /emu.sh $A/emu.sh" "$D?offset=$C" 2>/dev/null
sed -i "s/hw_timeout_multiplier 10/hw_timeout_multiplier 50/" $A/emu.sh; echo "setprop service.sf.prime_shader_cache 0; for k in sf re composer sf_binder sf_sched composer_callback; do setprop debug.sf.disable_sched_fifo_\$k 1; done; [ -n \"\$(getprop ro.hardware.vulkan)\" ] || setprop ro.hardware.vulkan pastel" >> $A/emu.sh
cat >> $A/emu.sh <<'I'
# the test needs root: started here, outside the group that init cleans up; the console shell of One UI is only the shell user
for c in /sys/fs/cgroup /acct /dev/acct /dev/cg2_bpf; do [ -e $c/cgroup.procs ] && echo $$ > $c/cgroup.procs; done
setprop dalvik.vm.extra-opts -Xps-profile-aot-code # usage lists also for fully compiled apps
setsid sh -c 'touch /dev/m3up; sh /cache/m3.sh 2>&1 | while IFS= read -r l; do printf "%s\n" "$l" > /dev/console; done' < /dev/null > /dev/null 2>&1 &
n=0; while [ ! -e /dev/m3up ] && [ $n -lt 40 ]; do sleep .5; n=$((n+1)); done
I
debugfs -w -R "write $HOME/oneui9/swcodec/libui.so libui-swcodec.so" "$D?offset=$C" 2>/dev/null; debugfs -w -R "write $P/${M:-m3-in.sh} m3.sh" "$D?offset=$C" 2>/dev/null
debugfs -w -R "rm /emu.sh" "$D?offset=$C" 2>/dev/null; debugfs -w -R "write $A/emu.sh emu.sh" "$D?offset=$C" 2>/dev/null
mkfifo $A/con; exec 3<>$A/con
nice -n 15 timeout ${TL:-4500} $S/q/bin/qemu-system-aarch64 -L $S/q/share/qemu -M virt,gic-version=2 -cpu cortex-a53 -smp 4 -m 1800 -accel tcg,thread=multi,tb-size=1024 -nographic -no-reboot -monitor none -kernel ~/oneui9/agents/ril/eo/arch/arm64/boot/Image -initrd $S/ramdisk-oneui9 -append "androidboot.oneui9emu=1 ${SW-androidboot.j3ril=1 j3_modem=1} $X" -drive if=none,id=d,file=$D,format=raw,cache=unsafe -device virtio-blk-device,drive=d,bus=virtio-mmio-bus.31 -netdev user,id=n,restrict=on -device virtio-net-device,netdev=n -serial stdio <&3 > $A/log 2>&1 &
Q=$!
while kill -0 $Q 2>/dev/null; do grep -aq "^M3 END" $A/log && { for i in $(seq 90); do kill -0 $Q 2>/dev/null || break; sleep 1; done; kill $Q 2>/dev/null && echo "restart did not finish" >> $A/log; break; }; sleep 3; done # after M3 END the phone restarts, which ends qemu; wait $Q 2>/dev/null
for f in m3log.gz m3out.tgz m3prof.tgz; do debugfs -R "dump /$f $A/$f" "$D?offset=$C" 2>/dev/null; done; rm -f $D $A/con; tr -d '\r' < $A/log | grep -a "^R " > $A/result.txt; wc -l $A/result.txt; head -c 9000 $A/result.txt; tr -d '\r' < $A/log | grep -aE 'oneui9: restart goes|reboot: Restarting system|restart did not finish' | tail -4; date
