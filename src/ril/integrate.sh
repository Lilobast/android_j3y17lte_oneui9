#!/bin/bash
# integrate.sh <root folder with system/> <fscfg> [test]: adds the modem parts to a One UI 9 image tree. New files only, except build.prop, where
# ro.radio.noril moves to j3ril-early.sh. "test" also adds the fake radio (emulator images only, never for the phone).
# Run after runtime.sh and m3-build.sh; then mkfs.erofs as usual (s2-image.sh).
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; A=~/oneui9/agents/ril; R=$1; F=$2; V=$R/system/vendor; [ -d $V/etc/vintf/manifest ] && [ -f $F ]
put(){ rm -f "$V/$2"; cp "$1" "$V/$2"; chmod $3 "$V/$2"; } # replaces, never writes into a hard-linked original
rm -rf $V/ril32 $V/etc/j3ril; cp -a $A/ril32 $V/ril32; python3 -I $P/libril-signal.py $V/ril32/vendor/lib/libril.so || { echo 'FAIL: libril signal'; exit 1; }; put $A/j3ril bin/j3ril 755; put $A/m3/radio_adapter.strip bin/hw/j3radio 755; put $P/rc/j3ril-early.sh bin/j3ril-early.sh 755; put $P/rc/j3ril.rc etc/init/j3ril.rc 644
# real copies, not links: the originals belong to the normal boot
mkdir -p $V/etc/j3ril; cp -r $V/etc/vintf/manifest $V/etc/j3ril/manifest; cp -r $V/etc/permissions $V/etc/j3ril/permissions; cp $P/rc/j3radio.xml $V/etc/j3ril/manifest/; cp $P/rc/j3radio2.xml $V/etc/j3ril/
for x in calling data gsm messaging radio.access subscription; do cp ~/los24/frameworks/native/data/etc/android.hardware.telephony.$x.xml $V/etc/j3ril/permissions/; done
find $V/etc/j3ril -type f -exec chmod 644 {} +
if grep -q "^ro.radio.noril=yes" $V/build.prop; then m=$(stat -c %a $V/build.prop); sed '/^ro.radio.noril=yes/d' $V/build.prop > $A/bp; put $A/bp build.prop $m; fi
if [ "$3" = test ]; then put $A/m3/fake_radio.strip bin/hw/fake_radio 755; put $P/rc/fake_radio.rc etc/init/fake_radio.rc 644; else rm -f $V/bin/hw/fake_radio $V/etc/init/fake_radio.rc; fi
grep -vE "^system/vendor/(ril32|etc/j3ril|bin/j3ril|bin/hw/j3radio|bin/hw/fake_radio|etc/init/(j3ril|fake_radio)\.rc)" $F > $A/fscfg.new
(cd $R; find system/vendor/ril32 system/vendor/etc/j3ril system/vendor/bin/j3ril* system/vendor/bin/hw/{j3radio,fake_radio} system/vendor/etc/init/{j3ril,fake_radio}.rc -printf '%p %y\n' 2>/dev/null) | while read f y; do
  case $f in */bin/*) echo "$f 0 2000 755 capabilities=0x0";; *) if [ $y = d ]; then m=755; else m=644; fi; echo "$f 0 0 $m capabilities=0x0";; esac; done >> $A/fscfg.new
cat $A/fscfg.new > $F; echo "integrated: $(grep -cE 'j3ril|ril32|j3radio|fake_radio' $F) entries, runtime $(du -sh $V/ril32 | cut -f1)"
