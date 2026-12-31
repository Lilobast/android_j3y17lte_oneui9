# swapdrv.sh <old driver> <new driver>: both pin lists follow to the new driver (WSL)
P=/mnt/e/Home/AI/LOS_J3/oneui9; F=/system/vendor/lib64/libgallium_dri.so
for L in $P/src/pin/o9pin.txt $P/src/pin/o9pin.panel.txt; do
 grep -q "^$F $(stat -c %s $1) " $L || { echo "$L: not the old driver"; continue; }
 python3 -I $P/src/pin/movepages.py $1 $2 $L $F | grep "^$F " | tail -1 > /tmp/n.txt; [ -s /tmp/n.txt ] || exit 1
 awk -v f=$F 'NR==FNR{n=$0;next} $1==f{print n;next}{print}' /tmp/n.txt $L > /tmp/l.txt; cp /tmp/l.txt $L; grep "^$F" $L | cut -c1-90
done
