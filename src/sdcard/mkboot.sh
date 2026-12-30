# mkboot.sh <boot-oneui9 image> <dtb> <output>: same boot image with another device tree
set -e; T=/mnt/e/Home/AI/LOS_J3/scripts/tools/samsung_bootimg.py; H=/mnt/e/Home/AI/LOS_J3/los24/scripts/tools/dtbh.py; W=$(mktemp -d ~/oneui9/scr/sdb.XXXX)
python3 -I $T unpack $1 $W/b > /dev/null; python3 -I $H unpack $W/b/dt $W/d > /dev/null; cp $2 $W/d/entry_0.dtb; python3 -I $H pack $W/d $W/dt.new > /dev/null
python3 -I $H unpack $W/dt.new $W/chk; cmp $W/chk/entry_0.dtb $2; cp $W/dt.new $W/b/dt; python3 -I $T repack $W/b $3 $W/b/ramdisk
python3 -I $T unpack $3 $W/c > /dev/null; for f in kernel ramdisk second; do cmp $W/b/$f $W/c/$f; done; cmp $W/dt.new $W/c/dt; ls -la $3; tail -c 16 $3 | xxd; rm -r "${W:?}"
