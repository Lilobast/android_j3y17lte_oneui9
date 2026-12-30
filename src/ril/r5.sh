P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; T=~/oneui9/kernel/ril; L=~/oneui9/agents/ril/k2.log
git -C $T checkout -q -- block/blk-core.c && python3 -I $P/kernel-import.py && python3 -I $P/kernel-ro.py $T || exit 1
rm -rf ~/oneui9/kernel/out-ril/drivers/misc/j3modem; git -C $T status --short
{ date; bash $P/kbuild.sh; r=$?; date; } > $L 2>&1; grep -vE "^make" $L | cut -c1-200 | tail -40
exit $r
