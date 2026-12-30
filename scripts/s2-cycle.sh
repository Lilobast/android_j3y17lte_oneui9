#!/bin/bash
# s2-cycle.sh <seconds> [console commands]: rebuild image + disk, boot in the emulator, show the first problems
S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; W=~/oneui9; set -e -o pipefail
bash $S/s2-all.sh > $W/cycle.log 2>&1; grep -E "MiB of|mkfs rc|keep-list" $W/cycle.log; bash $S/s2-boot.sh >> $W/cycle.log 2>&1; bash $S/s2-disk.sh >> $W/cycle.log 2>&1
bash $S/s2-emu.sh $1 $2
