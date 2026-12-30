#!/bin/bash
# s2-ril.sh: only with RIL=1, after s2-patch.sh and before s2-image.sh: Samsung's modem programs (32 bit, own root), the radio adapter, call routes in the audio library.
# Nothing starts by itself: see notes-ril.md section 4. Samsung's files: local images only, never publish.
set -e; S=/mnt/e/Home/AI/LOS_J3/oneui9; B=~/oneui9/build; A=~/oneui9/agents/ril; for f in $A/j3ril $A/m3/radio_adapter.strip $A/ril32; do [ -e $f ] || { echo "s2-ril: $f is missing (runtime.sh, m3-build.sh)"; exit 1; }; done
[ -z "$(find $S/src/ril -maxdepth 1 -name 'radio_*' -newer $A/m3/radio_adapter.strip)" ] || { echo "s2-ril: adapter older than its source"; exit 1; }
bash $S/src/ril/integrate.sh $B/root $B/fscfg
# the modem starts by itself after the start of Android, only with a kernel that has j3_modem=1 and androidboot.j3ril=1 (proven on the phone 2026-12-24)
grep -q '^persist.vendor.j3.ril=' $B/root/system/vendor/build.prop || echo 'persist.vendor.j3.ril=1' >> $B/root/system/vendor/build.prop
cat >> $B/fc <<'E'
/system/vendor/(ril32|etc/j3ril)(/.*)? u:object_r:vendor_file:s0
/system/vendor/bin/(j3ril|j3ril-early\.sh|hw/j3radio) u:object_r:vendor_file:s0
/system/vendor/etc/init/j3ril\.rc u:object_r:vendor_configs_file:s0
E
# camera app: only Samsung's (it works since test29); a second one makes every app ask which camera to use
rm -rf $B/root/system/product/app/Aperture
# GPS parts: Android sees a GPS only with androidboot.j3gps=1 on the kernel command line; the hardware is switched on only by persist.vendor.j3.gps=1
bash /mnt/e/Home/AI/LOS_J3/oneui9/src/gnss/integrate.sh $B/root $B/fscfg
cat >> $B/fc <<'E2'
/system/vendor/(gps32|etc/j3gnss)(/.*)? u:object_r:vendor_file:s0
/system/vendor/bin/(j3gps|j3gnss-early\.sh|hw/j3gnss) u:object_r:vendor_file:s0
/system/vendor/etc/init/j3zgnss\.rc u:object_r:vendor_configs_file:s0
E2
