#!/bin/bash
# Original owner/mode/capabilities/label of every file, read from read-only mounts of the donor images and our LOS 24 image
W=~/oneui9; M=$W/mnt; mkdir -p $M/{sys,prod,los} $W/meta
sudo modprobe erofs
sudo mount -o ro,loop -t erofs $W/s24fe/img/system.img $M/sys; sudo mount -o ro,loop -t erofs $W/s24fe/img/product.img $M/prod
L=~/los24/out/target/product/j3y17lte/system.img; if [ "$(xxd -p -l4 $L)" = 3aff26ed ]; then ~/los24/out/host/linux-x86/bin/simg2img $L $W/meta/los.img; L=$W/meta/los.img; fi
sudo mount -o ro,loop,noload $L $M/los
cat > $W/meta/d.py <<'P'
import os,sys
r,out=sys.argv[1:]
with open(out,'w') as f:
  for d,ds,fs in os.walk(r):
    for p in [d]+[os.path.join(d,x) for x in fs+[y for y in ds if os.path.islink(os.path.join(d,y))]]:
      s=os.lstat(p)
      def x(n):
        try: return os.getxattr(p,n,follow_symlinks=False)
        except OSError: return b''
      cap=x('security.capability'); c=0
      if cap: c=int.from_bytes(cap[4:8],'little')|int.from_bytes(cap[12:16],'little')<<32
      f.write('\t'.join([os.path.relpath(p,r),str(s.st_uid),str(s.st_gid),oct(s.st_mode&0o7777)[2:],hex(c),x('security.selinux').rstrip(b'\0').decode()])+'\n')
P
for n in sys prod los; do sudo python3 -I $W/meta/d.py $M/$n $W/meta/$n.tsv & done; wait
sudo umount $M/sys $M/prod $M/los; wc -l $W/meta/*.tsv; awk -F'\t' '$5!="0x0"' $W/meta/sys.tsv | head; grep -P "^(system/)?vendor/bin/hw/" $W/meta/los.tsv | head -4
~/los24/out/host/linux-x86/bin/mkfs.erofs --help 2>&1 | grep -A12 "Android-specific"; ~/los24/out/host/linux-x86/bin/mkfs.erofs --help 2>&1 | grep -iE "legacy|zfeature" 
