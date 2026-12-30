#!/bin/bash
# s2-test.sh <seconds>: rebuild, boot in the emulator with empty data, pull the logs
S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; nice -n 10 bash $S/s2-cycle.sh $1 $S/s2-emu-commands.txt; bash $S/s2-pull.sh | head -3; echo TESTDONE
