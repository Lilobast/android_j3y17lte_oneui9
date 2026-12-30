#!/bin/bash
# bootvar.sh <boot-oneui9 image> <kernel Image> <dtb or -> <extra or -> <output>: the same One UI 9 boot image with another kernel and device tree.
# Same change to the built-in command line as s2-boot.sh; <extra> (at most 13 characters, e.g. j3_camera=1) goes into the freed space. UNTESTED on the phone unless noted.
set -e; T=/mnt/e/Home/AI/LOS_J3/scripts/tools/samsung_bootimg.py; H=/mnt/e/Home/AI/LOS_J3/los24/scripts/tools/dtbh.py; W=$(mktemp -d ~/oneui9/scr/bv.XXXX)
python3 -I $T unpack $1 $W/b > /dev/null
python3 -I - $W/b/kernel $2 $W/k "$4" <<'P'
import sys
old=open(sys.argv[1],'rb').read(); b=open(sys.argv[2],'rb').read(); x=sys.argv[4]; x=b'' if x=='-' else x.encode()+b' '
a=b'j3_timeout=0 vt.global_cursor_default=0 '; s=b'j3_timeout=900 fbcon=map:1 '; n=(s+x).ljust(len(a)); assert len(n)==len(a),'extra too long'; assert b.count(a)==1 and old.count(s)==1; b=b.replace(a,n)
def cmd(y): i=y.find(s); j=y.rfind(b'\0',0,i)+1; return y[j:y.find(b'\0',i)].split()
o,m=cmd(old),cmd(b); assert not [w for w in o if w not in m],'options lost'; print('command line: same as the base image, plus',[w.decode() for w in m if w not in o])
assert b[56:60]==b'ARMd'; e=0x40080000+int.from_bytes(b[16:24],'little'); assert e<0x43000000; print('kernel ends at',hex(e)); open(sys.argv[3],'wb').write(b)
P
cp $W/k $W/b/kernel
if [ "$3" != - ]; then python3 -I $H unpack $W/b/dt $W/d > /dev/null; [ "$(ls $W/d/*.dtb | wc -l)" = 1 ]; cp $3 $W/d/entry_0.dtb; python3 -I $H pack $W/d $W/dt.new > /dev/null; python3 -I $H unpack $W/dt.new $W/chk > /dev/null; cmp $W/chk/entry_0.dtb $3; cp $W/dt.new $W/b/dt; fi
python3 -I $T repack $W/b $5 $W/b/ramdisk > /dev/null; python3 -I $T unpack $5 $W/c > /dev/null; for f in kernel ramdisk second dt; do cmp $W/b/$f $W/c/$f; done
[ $(stat -c %s $5) -le 33554432 ]; ls -la $5; rm -r "${W:?}"
