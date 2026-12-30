# run: bash pl.sh mfc mfc/t0-off.sh 20  - switch off: nothing may have changed. Touches no hardware (open must be refused)
P=/sys/module/s5p_mfc/parameters; [ -e $P/hrvc ] || { echo "STOP: this kernel has no MFC firmware runner"; exit 1; }
uname -v; echo "hrvc $(cat $P/hrvc) (must be N)"; grep MFC /sys/class/video4linux/video*/name; cat /sys/class/video4linux/video[01]/name
[ "$(cat $P/hrvc)" = N ] || { echo "STOP: switch is on"; exit 1; }
dd if=/dev/video0 of=/dev/null bs=1 count=1 2>&1 | head -1; echo "(expected: No such device)"
grep -c . /proc/vmallocinfo; grep -E "^0xffffff80(3|4)" /proc/vmallocinfo | tail -5; echo "(the last lines show whether 0xffffff8040000000-0xffffff8040111000 is free)"
ls -l /vendor/firmware/mfc_fw.bin /data/local/tmp/mfc_fw.bin 2>/dev/null; sha256sum /vendor/firmware/mfc_fw.bin 2>/dev/null | cut -c1-12; echo "(expected c405d35ca81a)"
dmesg | grep -i mfc | tail -5; echo "alive up $(cut -d. -f1 /proc/uptime)"
