#!/bin/bash
# m3-build.sh [targets]: compiles the adapter under the shared build lock, 6 jobs; prints only errors
P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; M=~/oneui9/agents/ril/m3; [ -s $M/seh/src/vendor/samsung/hardware/radio/sim/ISehRadioSim.aidl ] || python3 -I $P/seh-aidl.py ~/oneui9/agents/ril/fw-seh.txt $M/seh
python3 -I $P/seh-hooks.py $M/compat/libradiocompat
python3 -I $P/m3-gen.py nogen; cd $M
python3 -I $P/fix-up.py $M/compat/libradiocompat/include/libradiocompat/hidl12.h
flock ~/oneui9/kernel/build.lock nice -n 19 ~/los24/prebuilts/build-tools/linux-x86/bin/ninja -j6 -k 0 "$@" > ninja.log 2>&1; r=$?
grep -E "error:|undefined symbol" ninja.log | sed "s|$M/||" | sort | uniq -c | sort -rn | cut -c1-260 | head -${H:-40}; tail -1 ninja.log | cut -c1-120; echo "rc=$r"; ls -la $M/*.strip 2>/dev/null; date
