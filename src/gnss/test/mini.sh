#!/bin/bash
# mini.sh [kernel Image]: small emulator test (1-2 min, ramdisk only, no disk): the real 32-bit programs without GNSS hardware, then the whole chain with the fake library
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/gnss; W=~/oneui9/agents/gps; O=$W/out; M=$W/mini; K=${1:-~/oneui9/agents/ril/eo/arch/arm64/boot/Image}; mkdir -p $M; cd $M; rm -rf rd rd.gz
RR=~/oneui9/build/root/system; mkdir -p rd/{bin,proc,sys,dev,tmp,data,mnt2,linkerconfig,vendor,system/{bin,lib64,etc}}
cp -a $O/gps32 rd/vendor/gps32; cp -a $O/gps32 rd/vendor/gps32f; cp $O/test/gps.default.so rd/vendor/gps32f/vendor/lib/hw/
cp $O/j3gps $O/test/j3gnss_test rd/bin/; T=~/oneui9/agents/ril/ril32
# 32-bit shell and tools of the ril32 root for the script; Android 17's 64-bit linker and libraries for the service
cp -a $T rd/vendor/sh32; mkdir -p rd/system/lib; cp $T/system/bin/linker rd/system/bin/; cp -a $T/system/lib/. rd/system/lib/; cp -L $T/vendor/bin/sh rd/system/bin/sh; ln -s sh32/vendor/bin rd/vendor/bin; ln -s sh32/vendor/lib rd/vendor/lib
L=~/los24/out/soong/.intermediates
cp $(ls $RR/bin/bootstrap/linker64 $RR/bin/linker64 2>/dev/null | head -1) rd/system/bin/linker64
python3 -I - $RR rd/system/lib64 $O/test/j3gnss_test <<'PY'
import sys,os,subprocess,shutil
R,D,F=sys.argv[1:]; seen=set(); todo=[F]; dirs=[R+"/lib64/bootstrap",R+"/lib64",R+"/system_ext/lib64",R+"/vendor/lib64"]
while todo:
    p=todo.pop()
    for l in subprocess.run(["readelf","-d",p],capture_output=True,text=True).stdout.splitlines():
        if "(NEEDED)" not in l: continue
        n=l.split("[")[1].split("]")[0]
        if n in seen: continue
        seen.add(n); f=next((d+"/"+n for d in dirs if os.path.exists(d+"/"+n)),None)
        if not f: print("MISSING",n,p); continue
        shutil.copy(f,D+"/"+n); todo.append(f)
print(len(seen),"64-bit libraries")
PY
mkdir rd/live; for x in id tee cut grep dmesg pidof pkill ps sync tail tr sed; do ln -sf toybox_vendor rd/vendor/sh32/vendor/bin/$x; done; tar -C rd/live -xf /mnt/e/Home/AI/LOS_J3/oneui9/agents/gps/gps-live.tar; cp $P/test/mini-init.sh rd/init.sh; CL=$(ls -d ~/los24/prebuilts/clang/host/linux-x86/clang-*/bin/clang | tail -1); $CL --target=aarch64-linux-gnu -O1 -nostdlib -static -fuse-ld=lld -Wl,-e,_start -o rd/init /mnt/e/Home/AI/LOS_J3/oneui9/src/ril/mini-first.c
chmod 755 rd/init.sh rd/init rd/bin/* rd/system/bin/*; (cd rd; find . | cpio -o -H newc -R 0:0 2>/dev/null) | gzip -1 > rd.gz
G=$(ls ~/oneui9/kernel/out*/usr/gen_init_cpio | head -1); printf 'nod /dev/urandom 0444 0 0 c 1 9\nnod /dev/random 0444 0 0 c 1 8\nnod /dev/null 0666 0 0 c 1 3\nnod /dev/console 0600 0 0 c 5 1\n' > nodes; $G nodes | gzip -1 >> rd.gz
Q=~/oneui9/emupack/q; nice -n 10 timeout ${T2:-300} $Q/bin/qemu-system-aarch64 -L $Q/share/qemu -M virt,gic-version=2 -cpu cortex-a53 -smp 4 -m 1000 -accel tcg,thread=multi -nographic -no-reboot -monitor none -kernel $K -initrd rd.gz -append "rdinit=/init loglevel=5" -serial stdio < /dev/null > log 2>&1 || true
tr -d '\r' < log | grep -aE "^(MT|GT)" | tee result.txt; tail -3 log | cut -c1-200
