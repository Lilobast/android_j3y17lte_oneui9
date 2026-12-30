#!/bin/bash
# testimg.sh: my own emulator system image from the main session's finished image ~/oneui9/scr/t10a.img (only read) + modem parts + fake radio.
# Never touches ~/oneui9/build. Needs sudo for a read-only mount in my own folder and for reading owners/modes.
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; A=~/oneui9/agents/ril; S=${1:-~/oneui9/scr/t10a.img}; [ -s $S ]; mkdir -p $A/mnt
sudo mount -o ro,loop -t erofs $S $A/mnt; trap 'mountpoint -q $A/mnt && sudo umount $A/mnt' EXIT
sudo rm -rf $A/root; mkdir $A/root; sudo nice -n 19 cp -a $A/mnt/. $A/root/
sudo python3 -I - $A/mnt $A/fscfg $A/fc <<'Q'
# owner, mode, capabilities and label of every file, as mkfs.erofs wants them
import os,re,sys
r,out,fc=sys.argv[1:]
with open(out,'w') as f, open(fc,'w') as g:
  for d,ds,fs in os.walk(r):
    for p in [d]+[os.path.join(d,x) for x in fs+[y for y in ds if os.path.islink(os.path.join(d,y))]]:
      s=os.lstat(p); n=os.path.relpath(p,r); n='' if n=='.' else n
      def x(k):
        try: return os.getxattr(p,k,follow_symlinks=False)
        except OSError: return b''
      c=x('security.capability'); v=int.from_bytes(c[4:8],'little')|int.from_bytes(c[12:16],'little')<<32 if c else 0
      f.write(f"{n or '/'} {s.st_uid} {s.st_gid} {oct(s.st_mode&0o7777)[2:]} capabilities={hex(v)}\n")
      g.write(re.sub(r'([.^$?*+|\[\](){}\\])',r'\\\1','/'+n)+' '+x('security.selinux').rstrip(b'\0').decode()+'\n')
  g.write('/system/vendor/(ril32|etc/j3ril)(/.*)? u:object_r:vendor_file:s0\n/system/vendor/bin/(j3ril|j3ril-early\\.sh|hw/j3radio|hw/fake_radio) u:object_r:vendor_file:s0\n/system/vendor/etc/init/(j3ril|fake_radio)\\.rc u:object_r:vendor_configs_file:s0\n')
Q
sudo umount $A/mnt; sudo chown -R $(id -u):$(id -g) $A/root $A/fscfg $A/fc; wc -l $A/fscfg; bash $P/integrate.sh $A/root $A/fscfg test
cd $A; rm -f system.img; r=0; flock ~/oneui9/kernel/build.lock nice -n 19 taskset -c 0-5 ~/los24/out/host/linux-x86/bin/mkfs.erofs -zlz4hc -C4096 -T 1794196015 --mount-point / --fs-config-file fscfg --file-contexts fc system.img root > mk.log 2>&1 || r=$?
echo "mkfs rc=$r, $(( $(stat -c %s system.img)>>20 )) MiB of 2656"; [ $r = 0 ] || tail -3 mk.log
