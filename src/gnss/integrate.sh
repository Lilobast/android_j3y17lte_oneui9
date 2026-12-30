#!/bin/bash
# integrate.sh <root folder with system/> <fscfg> [on]: adds the GPS parts (build.sh first) to a One UI 9 image tree. New files only.
# Without "on" Android doesn't see a GPS (unless the kernel command line has androidboot.j3gps=1). With "on" vendor/build.prop gets ro.vendor.j3.gps=1: Android sees one.
# Either way the GNSS hardware stays off until vendor.j3.gps is set by hand or persist.vendor.j3.gps=1. Order against src/ril/integrate.sh doesn't matter.
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/gnss; O=~/oneui9/agents/gps/out; R=$1; F=$2; V=$R/system/vendor; [ -d $V/etc/vintf/manifest ] && [ -f $F ] && [ -x $O/gps32/vendor/bin/hw/gpsd ] && [ -x $O/j3gnss ]
put(){ rm -f "$V/$2"; cp "$1" "$V/$2"; chmod $3 "$V/$2"; } # replaces, never writes into a hard-linked original
rm -rf $V/gps32 $V/etc/j3gnss; cp -a $O/gps32 $V/gps32; mkdir -p $V/etc/j3gnss
put $O/j3gps bin/j3gps 755; put $O/j3gnss bin/hw/j3gnss 755; put $P/rc/j3gnss-early.sh bin/j3gnss-early.sh 755; put $P/rc/j3zgnss.rc etc/init/j3zgnss.rc 644
put $P/rc/manifest.xml etc/j3gnss/manifest.xml 644; put $P/rc/feature.xml etc/j3gnss/feature.xml 644; put $P/rc/manifest-off.xml etc/vintf/manifest/j3gnss.xml 644; put $P/rc/feature-off.xml etc/permissions/j3gnss.xml 644
X=""; if [ -d $V/etc/j3ril/manifest ]; then put $P/rc/manifest-off.xml etc/j3ril/manifest/j3gnss.xml 644; X="system/vendor/etc/j3ril/manifest/j3gnss.xml"; fi
if [ -d $V/etc/j3ril/permissions ]; then put $P/rc/feature-off.xml etc/j3ril/permissions/j3gnss.xml 644; X="$X system/vendor/etc/j3ril/permissions/j3gnss.xml"; fi
m=$(stat -c %a $V/build.prop); t=$(mktemp); sed '/^ro.vendor.j3.gps=/d' $V/build.prop > $t; if [ "$3" = on ]; then [ -z "$(tail -c1 $t)" ] || echo >> $t; echo ro.vendor.j3.gps=1 >> $t; fi; cmp -s $t $V/build.prop || put $t build.prop $m; rm -f $t
t=$(mktemp); grep -vE "^system/vendor/(gps32|etc/j3gnss|bin/j3gps|bin/j3gnss-early\.sh|bin/hw/j3gnss|etc/init/j3zgnss\.rc|etc/(j3ril/)?(vintf/)?(manifest|permissions)/j3gnss\.xml)( |/)" $F > $t
(cd $R; find system/vendor/gps32 system/vendor/etc/j3gnss system/vendor/bin/j3gps system/vendor/bin/j3gnss-early.sh system/vendor/bin/hw/j3gnss system/vendor/etc/init/j3zgnss.rc system/vendor/etc/vintf/manifest/j3gnss.xml system/vendor/etc/permissions/j3gnss.xml $X -printf '%p %y\n') | while read f y; do
  case $f in */bin/*) echo "$f 0 2000 755 capabilities=0x0";; *) if [ $y = d ]; then m=755; else m=644; fi; echo "$f 0 0 $m capabilities=0x0";; esac; done >> $t
cat $t > $F; rm -f $t; echo "GPS integrated: $(grep -cE 'gps32|j3gnss|j3gps|j3zgnss' $F) entries, root $(du -sh $V/gps32 | cut -f1), declared by default: $([ "$3" = on ] && echo yes || echo no)"
