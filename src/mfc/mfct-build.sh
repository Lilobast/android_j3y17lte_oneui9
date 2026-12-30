# WSL: mfct.c -> mfct (arm64) + the phone scripts t0..t6 with the tool and the test videos packed inside (videos: mk-ref.sh)
set -e; cd "$(dirname "$0")"; C=$(ls -d ~/los24/prebuilts/clang/host/linux-x86/clang-r*/bin/clang | tail -1)
$C --target=aarch64-linux-android35 --sysroot=$HOME/mesa-android/sysroot -O2 -Wall -fuse-ld=lld -s -o mfct mfct.c; ls -l mfct
python3 -I - "$PWD/" <<'P'
import gzip,base64,sys
W=sys.argv[1]
def pack(f,to):
    t=base64.b64encode(gzip.compress(open(W+f,'rb').read(),9)).decode()
    return "base64 -d <<'E' | gunzip > %s\n%s\nE\n"%(to,'\n'.join(t[i:i+76] for i in range(0,len(t),76)))
T='/data/local/tmp/'
pre='''# made by mfct-build.sh; run: bash pl.sh mfc mfc/%s %d
P=/sys/module/s5p_mfc/parameters; [ -e $P/hrvc ] || { echo "STOP: this kernel has no MFC firmware runner (boot-mfc*)"; exit 1; }
[ -f /vendor/firmware/mfc_fw.bin ] || [ -f /data/local/tmp/mfc_fw.bin ] || { echo "STOP: mfc_fw.bin is not on the phone"; exit 1; }
[ -f /vendor/firmware/mfc_fw.bin ] || echo -n /data/local/tmp/mfc_fw.bin > $P/hrvc_fw
dmesg | grep -qE "MFC stays powered|did not finish" && { echo "STOP: the MFC failed in this boot, restart the phone first"; exit 1; }
[ "$(cat /sys/class/video4linux/video0/name)" = s5p-mfc-dec ] || { echo "STOP: video0 is not the MFC"; exit 1; }
'''
run='''chmod 755 /data/local/tmp/mfct; G=/data/local/tmp/mfct; cd /data/local/tmp
L=$(cut -f1 /proc/sys/kernel/printk); echo 8 > /proc/sys/kernel/printk; sync; t0=$(cut -d. -f1 /proc/uptime)
echo %d > $P/hrvc_stage; echo 1 > $P/hrvc
'''
post='''echo 0 > $P/hrvc; sleep 1
dmesg | awk -F'[][]' -v t=$t0 '{split($2,a," "); if(a[1]+0>=t)print}' | grep -iE "mfc|vmalloc|vmap|Unable|WARN|BUG|Call trace|SError|video" | grep -v "mfct: " | cut -c1-170 | sed 's/^/k /' | tail -40
echo "irq $(grep -i mfc /proc/interrupts | awk '{print $2+$3+$4+$5}'), $(grep -i CmaFree /proc/meminfo | tr -s ' ')"
echo $L > /proc/sys/kernel/printk; echo "alive up $(cut -d. -f1 /proc/uptime)"
'''
def w(n,stage,body,files=(),s=40):
    x=pre%(n,s)+pack('mfct',T+'mfct')+''.join(pack(a,T+a) for a in files)+run%stage+body+post
    open(W+n,'w',newline='\n').write(x)
w('t1-power.sh',0,'$G open\n')
w('t2-fw.sh',1,'$G open\nsleep 1\necho 2 > $P/hrvc_stage; $G open\n')
w('t3-open.sh',3,'$G open; sleep 1; $G open\ngrep -E "^0xffffff8040" /proc/vmallocinfo\n')
w('t4-header.sh',3,'$G header small.h264\n',['small.h264'])
w('t5-decode.sh',3,'$G dec small.h264 small.crc 1 && sleep 1 && $G dec small.h264 small.crc 0\n',['small.h264','small.crc'])
w('t6-720p.sh',3,'$G dec hd.h264 hd.crc 0 && $G speed hd.h264 10 && $G dec small.h264 small.crc 0\n',['hd.h264','hd.crc','small.h264','small.crc'],45)
P
cat > t0-off.sh <<'S'
# run: bash pl.sh mfc mfc/t0-off.sh 20  - switch off: nothing may have changed. Touches no hardware (open must be refused)
P=/sys/module/s5p_mfc/parameters; [ -e $P/hrvc ] || { echo "STOP: this kernel has no MFC firmware runner"; exit 1; }
uname -v; echo "hrvc $(cat $P/hrvc) (must be N)"; grep MFC /sys/class/video4linux/video*/name; cat /sys/class/video4linux/video[01]/name
[ "$(cat $P/hrvc)" = N ] || { echo "STOP: switch is on"; exit 1; }
dd if=/dev/video0 of=/dev/null bs=1 count=1 2>&1 | head -1; echo "(expected: No such device)"
grep -c . /proc/vmallocinfo; grep -E "^0xffffff80(3|4)" /proc/vmallocinfo | tail -5; echo "(the last lines show whether 0xffffff8040000000-0xffffff8040111000 is free)"
ls -l /vendor/firmware/mfc_fw.bin /data/local/tmp/mfc_fw.bin 2>/dev/null; sha256sum /vendor/firmware/mfc_fw.bin 2>/dev/null | cut -c1-12; echo "(expected c405d35ca81a)"
dmesg | grep -i mfc | tail -5; echo "alive up $(cut -d. -f1 /proc/uptime)"
S
for f in t?-*.sh; do sh -n $f && echo "$f $(stat -c %s $f)"; done
