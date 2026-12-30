#!/bin/bash
# test 1 under the main session's rules: after its t10hot run, one emulator at a time (emu.lock), at least 3 GB RAM free; fake disks only
P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; A=~/oneui9/agents/ril; D=~/oneui9/agents/smooth/emu/ab/t10hot/done
until [ -e $D ]; do sleep 10; done; echo "t10hot done"; until [ -s $A/eo/arch/arm64/boot/Image ] && [ -x $A/j3ril ]; do sleep 10; done
exec flock ~/oneui9/scr/emu.lock bash -c 'until [ $(awk "/MemAvailable/{print int(\$2/1024)}" /proc/meminfo) -ge 3072 ]; do sleep 10; done; date; bash '$P'/mini.sh; date'
