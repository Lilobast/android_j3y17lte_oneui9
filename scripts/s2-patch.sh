#!/bin/bash
# Changes the assembled tree (properties, init, CPU fix, SELinux policy), then builds the EROFS system image.
set -e
W=~/oneui9; R=$W/build/root; Y=$R/system; V=$Y/vendor; S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; H=~/los24/out/host/linux-x86/bin
# 1. CPU: retaa/retab -> ret (paciasp is a NOP on the A53, so the return address is never signed)
python3 -I - $Y <<'P'
import os,sys
t=0
for b in ('lib64','bin'):
  for d,_,n in os.walk(f'{sys.argv[1]}/{b}'):
    for x in n:
      p=os.path.join(d,x)
      if os.path.islink(p): continue
      s=open(p,'rb').read()
      if s[:5]!=b'\x7fELF\x02': continue
      b2=bytearray(s); c=0
      for w in (b'\xff\x0b\x5f\xd6',b'\xff\x0f\x5f\xd6'):
        i=s.find(w)
        while i>=0:
          if i%4==0: b2[i:i+4]=b'\xc0\x03\x5f\xd6'; c+=1
          i=s.find(w,i+1)
      if c:
        m=os.stat(p).st_mode; os.unlink(p); open(p,'wb').write(b2); os.chmod(p,m); print('ret patch',c,p[len(sys.argv[1]):]); t+=c
print('total',t)
P
# 1b. compositor: fewer blur strengths while something opens, same look (src/sfblur/sfblur.py says why)
F=$Y/bin/surfaceflinger; python3 -I $S/../src/sfblur/sfblur.py $F $W/build/sf.new; cp --remove-destination $W/build/sf.new $F; chmod 755 $F; rm $W/build/sf.new
# 2. init: no EFS access, no reboot when a service fails (bring-up)
for f in $(find $Y/etc/init $Y/system_ext/etc/init $Y/product/etc/init $V/etc/init $R/*.rc -name '*.rc' 2>/dev/null); do
  sed -i -E '/^\s*(mkdir|chown|chmod|copy|copy_per_line|write|mount|umount|wait|rm|rmdir|symlink|restorecon|restorecon_recursive|exec|exec_background)\s.*(\/|\s)(sec_)?(cp)?efs(\/|\s|$)/d; /^\s+(critical|reboot_on_failure)(\s|$)/d' $f; done
echo "efs lines left:"; grep -rnE '(/|\s)(sec_)?(cp)?efs(/|\s|$)' $Y/etc/init $Y/system_ext/etc/init $V/etc/init $R/*.rc | sed "s#$R##" | cut -c1-160 || true
# 3. fstab: SYSTEM is EROFS, EFS/CPEFS not mounted
sed -E -e '/\/(cp)?efs /d' -e 's#^(\S+/SYSTEM\s+/system\s+)ext4(\s+)ro,noatime#\1erofs\2ro#' $V/etc/fstab.samsungexynos7570 > $W/build/fstab; cp --remove-destination $W/build/fstab $V/etc/fstab.samsungexynos7570; grep -v '^#' $W/build/fstab
# 4. write guard and marker log, before /data is mounted
cp $S/s2-roguard.sh $V/bin/oneui9-roguard.sh; chmod 755 $V/bin/oneui9-roguard.sh
cp $S/oneui9-tune.sh $V/bin/; chmod 755 $V/bin/oneui9-tune.sh
cp ~/oneui9/pinbin/o9nohal $V/bin/o9nohal; chmod 755 $V/bin/o9nohal; cp ~/oneui9/agents/abxtext/abxtext $V/bin/o9abx; chmod 755 $V/bin/o9abx; cp ~/oneui9/pinbin/o9pin $V/bin/o9pin; chmod 755 $V/bin/o9pin; cp $S/../src/pin/o9pin.txt $V/etc/o9pin.txt; chmod 644 $V/etc/o9pin.txt
cat > $V/etc/init/oneui9.rc <<'I'
on early-fs
    exec u:r:vendor_init:s0 root root -- /system/bin/sh /vendor/bin/oneui9-roguard.sh
on property:sys.boot_completed=1
    write /dev/kmsg "oneui9: boot completed"
    exec_background u:r:shell:s0 shell shell -- /system/bin/settings put global device_provisioned 1
    exec_background u:r:shell:s0 shell shell -- /system/bin/settings put secure user_setup_complete 1
    exec_background u:r:shell:s0 shell shell -- /system/bin/settings put system aod_mode 0
    exec_background u:r:shell:s0 shell shell -- /system/bin/settings put secure touch_and_hold_to_search 0
# frame and delay recording during every animation: on only because of ro.debuggable=1, Samsung's phones have it off
    exec_background u:r:shell:s0 shell shell -- /system/bin/cmd device_config put interaction_jank_monitor enabled false
    exec_background u:r:shell:s0 shell shell -- /system/bin/cmd device_config put latency_tracker enabled false
# safety net for the graphics driver loaded in zygote (s2-smooth9.sh): if zygote ever stops, its next start leaves the driver alone, so no boot loop
on property:init.svc.zygote=restarting
    setprop ro.zygote.disable_gl_preload true
on post-fs-data
    exec u:r:vendor_init:s0 root root -- /system/bin/sh /vendor/bin/oneui9-tune.sh
# video codecs (Google's module has its own libui, which refuses our memory allocator): patched copy over it, before the codec service starts
    mount none /system/etc/o9-libui-swcodec.so /apex/com.android.media.swcodec/lib64/libui.so bind
# H.264 encoder and decoder with the phone's video chip (src/mfc/codec; software if the chip is off or refuses): recording 18 -> 29 pictures per second, 1080p playback 7 -> 30 on the phone, 2026-12-26
    mount none /system/etc/o9-avcenc.so /apex/com.android.media.swcodec/lib64/libcodec2_soft_avcenc.so bind
    mount none /system/etc/o9-avcdec.so /apex/com.android.media.swcodec/lib64/libcodec2_soft_avcdec.so bind
# the chip itself: only once Android is up, so a problem with it can never stop the start. Off: setprop persist.vendor.j3.mfc 0 and restart
on property:sys.boot_completed=1 && property:persist.vendor.j3.mfc=1
    write /sys/module/s5p_mfc/parameters/hrvc_stage 3
    write /sys/module/s5p_mfc/parameters/hrvc 1
# tester image: the kernel's way back to TWRP after 15 minutes only guards the start
on property:sys.boot_completed=1 && property:ro.vendor.j3.tester=1
    write /sys/module/j3_bringup/parameters/timer 0
# keeping freed window pictures (src/kernel-ionkeep.py) is off: +1 fps, but memory requests failed at 3 of 3 camera starts (off: 0 of 3)
on init
    write /sys/module/ion_cma_keep/parameters/keep_mb 0
on boot
    exec_background u:r:vendor_init:s0 root root -- /system/bin/sh /vendor/bin/oneui9-wifimac.sh
# screen modes and blue light filter of the panel (src/kernel-mdnie.py)
    chown system system /sys/class/mdnie/mdnie/mode
    chown system system /sys/class/mdnie/mdnie/scenario
    chown system system /sys/class/mdnie/mdnie/night_mode
    chown system system /sys/class/mdnie/mdnie/whiteRGB
# the app on screen gets the processor before background work (nobody set these: all groups weighed the same)
    write /dev/cpuctl/top-app/cpu.shares 4096
    write /dev/cpuctl/foreground_window/cpu.shares 4096
    write /dev/cpuctl/foreground/cpu.shares 4096
    write /dev/cpuctl/system/cpu.shares 4096
    write /dev/cpuctl/system-background/cpu.shares 512
    write /dev/cpuctl/background/cpu.shares 512
    write /dev/cpuctl/dex2oat/cpu.shares 256
# Restart and Power off do what they say once Android was up. A boot that never finishes, a frozen phone and a crash still end in TWRP.
# From the PC: "adb shell setprop debug.j3.twrp 1" and then "adb reboot" goes to TWRP.
# TWRP hangs at its start on Android's binary form of this file (src/abxtext); Android reads both forms
on property:sys.boot_completed=1
    exec_background u:r:vendor_init:s0 root root -- /vendor/bin/o9abx /data/system/storage.xml
    exec_background u:r:vendor_init:s0 root root -- /system/bin/sh /vendor/bin/o9abxl.sh
    exec_background u:r:vendor_init:s0 root root -- /system/bin/sh /vendor/bin/o9apps.sh
on shutdown
    rm /data/misc/o9speed.try
    exec u:r:vendor_init:s0 root root -- /vendor/bin/o9abx /data/system/storage.xml
on shutdown && property:sys.boot_completed=1
    write /sys/module/exynos_reboot/parameters/force_recovery 0
    write /dev/kmsg "oneui9: restart goes to Android"
on shutdown && property:debug.j3.twrp=1
    write /sys/module/exynos_reboot/parameters/force_recovery 1
    write /dev/kmsg "oneui9: restart goes to TWRP"
# Samsung security services this phone lacks: refuse at once instead of a 5 s sleep per request (src/nohal)
service o9nohal /vendor/bin/o9nohal
    class hal
    user system
    group system misc
    seclabel u:r:vendor_init:s0
# Samsung's PageBoost: reads again, in one go, what an app read from storage at its last start. Its start entry was in the S24 FE's vendor files.
service pageboostd /system/bin/pageboostd
    class main
    user system
    group system mount radio net_bt sdcard_rw shell media media_rw
    socket pageboostd seqpacket 0660 system system
    disabled
on property:sys.boot_completed=1 && property:vendor.oneui9.pageboost=1
    start pageboostd
# the interface's most used code stays in memory (src/pin, list made by logs-phone/run14/hot.sh)
service o9pin /vendor/bin/o9pin /vendor/etc/o9pin.txt ${vendor.oneui9.pin_mb:-0}
    class main
    user root
    group root
    seclabel u:r:vendor_init:s0
    oom_score_adjust -900
    disabled
    oneshot
on property:sys.boot_completed=1 && property:vendor.oneui9.pin=1
    start o9pin
# emulator only: this property comes from the emulator's command line, never from the phone's
on post-fs && property:ro.boot.oneui9emu=1
    exec u:r:vendor_init:s0 root root -- /system/bin/sh /cache/emu.sh
I
# services that need Samsung security hardware, touch misc/param, or reboot a slow boot; our rild stays off (no modem work)
for r in fabric_crypto kss.init misctrl kcmdlinectrl kcmdlinemodprobe mtectrl init.sec-heatmap insthk_teegris bootchecker ztd digitalkey_init_ble_tss2 skpm; do rm -f $Y/etc/init/$r.rc; done
rm -f $V/etc/init/rild.rc
# no modem in this image: these poll the radio service forever, and at_distributor (root) looks in /efs and PARAM
sed -i -E '/^service (at_distributor|SMD-daemon|DR-daemon|BCS-daemon|imsd) /a\    disabled' $Y/etc/init/init.rilcommon.rc $Y/etc/init/init.rilchip.slsi.rc $Y/etc/init/imsd.rc
# with the setup wizard, the wizard itself says when the setup is done
[ -z "$GMS" ] || { sed -i -E '/settings put (global device_provisioned|secure user_setup_complete) 1$/d' $V/etc/init/oneui9.rc; [ $(grep -c '/system/bin/settings put' $V/etc/init/oneui9.rc) = 2 ]
 cp $S/oneui9-setupguard.sh $V/bin/; chmod 755 $V/bin/oneui9-setupguard.sh
 printf 'on property:sys.boot_completed=1\n    exec_background u:r:shell:s0 shell shell -- /system/bin/sh /vendor/bin/oneui9-setupguard.sh\n' >> $V/etc/init/oneui9.rc; }
# steady Wi-Fi address made from the serial number (the real one is in EFS, which we never touch)
cp $S/s2-wifimac.sh $V/bin/oneui9-wifimac.sh; chmod 755 $V/bin/oneui9-wifimac.sh
# Samsung user names used by the donor's init files
for f in passwd group; do cp --remove-destination $W/s24fe/fs/vendor/etc/$f $V/etc/$f; done
# labels: these four files sit in /system/vendor and had no domain (init refuses to start them)
cat >> $V/etc/selinux/vendor_file_contexts <<'I'

/(vendor|system/vendor)/bin/hw/android\.hardware\.composer\.hwc3-service\.j3 u:object_r:hal_graphics_composer_default_exec:s0
/(vendor|system/vendor)/bin/hw/android\.hardware\.health-service\.samsung u:object_r:hal_health_default_exec:s0
/(vendor|system/vendor)/bin/hw/android\.hardware\.nfc@1\.2-service\.samsung u:object_r:hal_nfc_default_exec:s0
/(vendor|system/vendor)/bin/hw/android\.hardware\.gatekeeper@1\.0-service\.software u:object_r:hal_gatekeeper_default_exec:s0
I
# USB: all One UI modes (the donor's rules need functions we don't have; without this USB never comes up)
python3 -I $S/s2-usbrc.py > $W/build/usb.rc; cp --remove-destination $W/build/usb.rc $Y/etc/init/hw/init.usb.configfs.rc; chmod 644 $Y/etc/init/hw/init.usb.configfs.rc
# libui: accept our gralloc (mapper 2.1) on API 36+, like LOS 24's legacy_gralloc switch: cmp w0,#0x23 -> cmp w0,#0x7ff after android_get_device_api_level
python3 -I - $Y/lib64/libui.so <<'P'
import sys,os
p=sys.argv[1]; d=open(p,'rb').read(); a=bytes.fromhex('1f8c0071'); b=bytes.fromhex('1ffc1f71'); o=bytearray(d); n=0
for i in range(4,len(d)-3,4):
  if d[i:i+4]==a and d[i-1]>>2==0x25: o[i:i+4]=b; n+=1
assert n==3,('libui api checks',n)
os.unlink(p); open(p,'wb').write(o); os.chmod(p,0o644); print('libui: 3 gralloc checks patched')
P
# the same for the software video codecs: Google's swcodec module brings its own libui (src/swcodec/mk.py); the signed module itself stays as it is
echo "d66fd3d1b7d3f3686a9ba685dc49199bd6ed8fbe6ed5bccb039768a1a0608fa9  $Y/apex/com.google.android.media.swcodec_compressed.apex" | sha256sum --quiet -c || { echo "FAIL: another swcodec module: make swcodec/libui.so again (src/swcodec/mk.py)"; exit 1; }
echo "06e77ff491faf5c9578051e76a513bfa1771bd96567695cddaf12ad0cc2b4140  $W/swcodec/libui.so" | sha256sum --quiet -c
cp --remove-destination $W/swcodec/libui.so $Y/etc/o9-libui-swcodec.so; chmod 644 $Y/etc/o9-libui-swcodec.so
# built from AOSP's source with src/mfc/codec/build.py, tested on the phone; the chip's firmware is the J3's own (stays local)
(cd $S/../out/avc && sha256sum --quiet -c $S/../src/mfc/codec/libs.sha256)
for k in enc dec; do cp --remove-destination $S/../out/avc/libcodec2_soft_avc$k.so $Y/etc/o9-avc$k.so; chmod 644 $Y/etc/o9-avc$k.so; done
echo "c405d35ca81a31d97f291a41192014ba3ee68dbdc33ad8b5e427737e60db7b30  $W/mfc/mfc_fw.bin" | sha256sum --quiet -c; mkdir -p $V/firmware; cp --remove-destination $W/mfc/mfc_fw.bin $V/firmware/mfc_fw.bin; chmod 644 $V/firmware/mfc_fw.bin
# Samsung's camera and gallery demand libOpenCL.so. If no list names it, Android drops all their shared libraries and with them their compiled code (test24). The name on the vendor list is enough, the apps run without the file.
# Never put it into /system/etc/public.libraries-*.txt: names without a company part abort zygote there.
[ ! -e $V/etc/public.libraries.txt ] || grep -qx libOpenCL.so $V/etc/public.libraries.txt || { echo "vendor library list exists, look first"; exit 1; }
rm -f $V/etc/public.libraries.txt; echo libOpenCL.so > $V/etc/public.libraries.txt; chmod 644 $V/etc/public.libraries.txt
# permissions split from apps we removed (Google Play services) would kill system_server
[ -n "$GMS" ] || python3 -I - $Y/product/etc/permissions/split-permissions-google.xml <<'P'
import re,sys,os
p=sys.argv[1]; s=open(p).read(); s2,n=re.subn(r'\s*<split-permission\s+name="com\.google\.android\.gms\.[^"]*".*?</split-permission>','',s,flags=re.S); assert n>=1; os.unlink(p); open(p,'w').write(s2); os.chmod(p,0o644); print('split permissions removed:',n)
P
# Samsung's ExtendedEthernetService crashes when Android starts no Ethernet service; the feature starts it without touching USB roles
printf '<permissions>\n    <feature name="android.hardware.ethernet" />\n</permissions>\n' > $V/etc/permissions/android.hardware.ethernet.xml; chmod 644 $V/etc/permissions/android.hardware.ethernet.xml
# protected broadcasts of the removed Samsung apps
bash $S/s2-broadcasts.sh; mkdir -p $Y/priv-app/O9Broadcasts; cp ~/oneui9/O9Broadcasts.apk $Y/priv-app/O9Broadcasts/; chmod 644 $Y/priv-app/O9Broadcasts/O9Broadcasts.apk
python3 -I - $Y/etc/sysconfig/allowed-system-preload-apps.xml <<'P'
import re,sys,os
p=sys.argv[1]; s=open(p).read(); m=re.search(r'^.*com\.samsung\.android\.themecenter.*$',s,re.M); assert m
s=s.replace(m.group(0),m.group(0)+'\n'+m.group(0).replace('com.samsung.android.themecenter','org.j3.oneui9.broadcasts')+''.join('\n'+m.group(0).replace('com.samsung.android.themecenter','org.j3.oneui9.'+x) for x in ('setup','screen','screenui','notel','wifi')),1); os.unlink(p); open(p,'w').write(s); os.chmod(p,0o644)
P
# the S24 FE's camera hole and rounded corners
bash $S/s2-overlay.sh $Y
# hardware the J3 has or doesn't have: brightness steps, fingerprint/face, charging flags, torch levels
bash $S/../agents/hw/ready/s2-hw.sh $Y
# camera library, firmware and test programs; inactive without the camera kernel
bash $S/s2-camera.sh $Y
# Samsung's camera, gallery and video player
bash $S/s2-samsungcam.sh $Y
# boot/shutdown logos are made for 1080x2340: keep their shape
python3 -I $S/s2-bootanim.py $Y/bin/bootanimation
# Knox Guard: no TA/HAL on the J3, so it locks the phone (3010). Service start skipped, its app left out (user OK 2026-12-22)
python3 -I $S/../logs-phone/smooth/ready/s2-noknoxguard-crc.py $Y/framework   # keeps the CRC: compiled system parts stay valid
# logo stays on the screen when the graphics service starts (no black screen before the boot animation)
python3 -I $S/../agents/bootlogo/ready/s2-hwclogo.py $V/bin/hw/android.hardware.composer.hwc3-service.j3
# 5. properties
# no loading of whole compiled files (up to 100 MB each) at every app start: they push the rest of the code out of the J3's 2 GB
sed -i -E 's/^(dalvik\.vm\.madvise\.(odex|vdex)file\.size)=.*/\1=0/' $Y/build.prop; [ $(grep -cE '^dalvik\.vm\.madvise\.(odex|vdex)file\.size=0$' $Y/build.prop) = 2 ]
# factory reset protection: One UI formats PERSISTENT at boot (seen in the emulator, stopped by the write guard). Switched off here.
sed -i '/^ro\.frp\.pst=/d' $Y/product/etc/build.prop; sed -i '/by-name\/PERSISTENT/d' $V/etc/init/hw/init.samsungexynos7570.rc
sed -i -E 's/^(ro\.odm\.product\.cpu\.abilist)=.*/\1=arm64-v8a/; s/^(ro\.odm\.product\.cpu\.abilist32)=.*/\1=/' $V/odm/etc/build.prop
sed -i -E 's/^ro.adb.secure=1/ro.adb.secure=0/; s/^ro.debuggable=0/ro.debuggable=1/' $Y/build.prop $Y/product/etc/build.prop $Y/system_ext/etc/build.prop
sed -i -E '/^(debug\.hwui\.renderer|ro\.hwui\.use_vulkan|ro\.zygote|ro\.vendor\.product\.cpu\.abilist.*|ro\.bionic\.2nd.*|dalvik\.vm\.isa\.arm\..*|persist\.sys\.usb\.config|ro\.config\.(ringtone|notification_sound|alarm_alert))=/d' $V/build.prop
# model name: what the bootloader of this phone reports (SM-J330F, SM-J330FN, SM-J330G...) instead of the donor's SM-S721B (user, 2026-12-31)
for f in $Y/build.prop $Y/product/etc/build.prop $Y/system_ext/etc/build.prop $V/build.prop $V/odm/etc/build.prop $V/odm_dlkm/etc/build.prop $V/vendor_dlkm/etc/build.prop; do [ ! -f $f ] || sed -i -E '/^ro\.product\.([a-z_]+\.)?model=/d' $f; done
{ echo 'on early-init'; for p in '' system. product. system_ext. vendor. odm.; do echo "    setprop ro.product.${p}model \${ro.boot.em.model:-SM-J330F}"; done; } > $Y/etc/init/j3model.rc; chmod 644 $Y/etc/init/j3model.rc
# things the J3 does not have or need (user, 2026-12-26): DeX (Settings always shows it on phones without a DisplayPort driver: its menu line gets the controller of the missing Quick Share), covers, always-on display
for f in com.sec.feature.cover com.sec.feature.cover.flip com.sec.feature.cover.sview com.sec.feature.cover.clearcameraviewcover com.sec.feature.nfc_authentication_cover com.samsung.feature.aodservice_v10; do rm $Y/etc/permissions/$f.xml; done
echo '<?xml version="1.0" encoding="utf-8"?><config><component-override package="com.sec.android.app.launcher" class="com.honeyspace.dexservice.DesktopModeTile" enabled="false"/></config>' > $Y/etc/sysconfig/oneui9-j3.xml; chmod 644 $Y/etc/sysconfig/oneui9-j3.xml
# USB starts in file transfer mode, as on a Samsung phone; the donor's line says charging only and wins over vendor/build.prop (tester: "MTP doesn't work")
[ $(grep -c '^persist.sys.usb.config=sec_charging$' $Y/product/etc/build.prop) = 1 ] || { echo 'FAIL: USB default'; exit 1; }
sed -i "s/^persist.sys.usb.config=sec_charging$/persist.sys.usb.config=mtp$([ -n "$TESTER" ] || echo ,adb)/" $Y/product/etc/build.prop
# headphones: these two controls take a left and a right value; with one the sound library skips them
M=$V/etc/mixer_paths.xml; sed -i -E 's/(name="(Headphone Volume|DAC Gain)" value=")(128|114|60)"/\1\3 \3"/; s/"128 128"/"127 127"/' $M
[ $(grep -cE '"(Headphone Volume|DAC Gain)" value="[0-9]+ [0-9]+"' $M) = $(grep -cE '"(Headphone Volume|DAC Gain)"' $M) ] || { echo 'FAIL: headphone values'; exit 1; }
# TESTER=1: a PC needs the phone's OK for adb, no open root shell on the USB serial port, and no return to TWRP once Android is up
[ -z "$TESTER" ] || { sed -i -E 's/^ro.adb.secure=0/ro.adb.secure=1/' $Y/build.prop $Y/product/etc/build.prop $Y/system_ext/etc/build.prop; sed -i "/^on property:vendor.j3.acm_ready=1 && property:ro.boot.j3sh=1/,/start j3sh/d" $V/etc/init/hw/init.samsungexynos7570.rc; }
cat >> $V/build.prop <<'I'
# One UI 9 test image
ro.zygote=zygote64
ro.vendor.product.cpu.abilist=arm64-v8a
ro.vendor.product.cpu.abilist32=
ro.vendor.product.cpu.abilist64=arm64-v8a
persist.sys.usb.config=mtp,adb
ro.sf.lcd_density=320
debug.hwui.renderer=skiagl
ro.hwui.use_vulkan=false
dalvik.vm.dex2oat64.enabled=true
dalvik.vm.heapstartsize=8m
dalvik.vm.heapgrowthlimit=128m
dalvik.vm.heapsize=512m
dalvik.vm.heaptargetutilization=0.6
dalvik.vm.heapminfree=2m
dalvik.vm.heapmaxfree=24m
# debug and info messages off: 9 % less work for System UI, 7 % for the whole phone (measured); "setprop log.tag V" brings them back
log.tag=W
ro.config.ringtone=Galaxy_Bells.ogg
ro.config.notification_sound=Spaceline.ogg
ro.config.alarm_alert=Homecoming.ogg
ro.setupwizard.mode=DISABLED
ro.radio.noril=yes
# the J3 has real back/home/recents keys
qemu.hw.mainkeys=1
# Mali-T720: a blend shader must lie in the same 16 MB as the pixel shader, which nothing guarantees; when it doesn't, the GPU
# jumps to garbage (INSTR_INVALID_PC) and drops the tile. Skia needs blend shaders for dual-source blending, so hide that from it.
debug.mesa.extension.override=-GL_EXT_blend_func_extended
I
sed -i 's#64_32.rc#64.rc#' $V/etc/init/boringssl_self_test.rc
# 5b. Bluetooth: HAL present but gated (off after flashing), A2DP provider in the audio service, LE Audio off
bash $S/../agents/bt/ready/s2-bt.sh $Y
# 6. SELinux: policy compiled here from the donor's rules + our vendor's
P=$Y/etc/selinux; X=$Y/system_ext/etc/selinux; Q=$Y/product/etc/selinux; Z=$V/etc/selinux; v=202604; l=()
for f in $P/plat_sepolicy.cil $P/mapping/$v.cil $P/plat_sepolicy_genfs_$v.cil $X/system_ext_sepolicy.cil $X/mapping/$v.cil $Q/product_sepolicy.cil $Q/mapping/$v.cil $Z/plat_pub_versioned.cil $Z/vendor_sepolicy.cil; do [ -s $f ] && l+=($f); done
$H/secilc ${l[@]} -m -M true -G -N -c 30 -o $W/build/policy -f /dev/null 2> $W/build/secilc.log || { head -20 $W/build/secilc.log; exit 1; }
cp --remove-destination $W/build/policy $Z/precompiled_sepolicy; ls -la $Z/precompiled_sepolicy
cp --remove-destination $P/plat_sepolicy_and_mapping.sha256 $Z/precompiled_sepolicy.plat_sepolicy_and_mapping.sha256
cp --remove-destination $X/system_ext_sepolicy_and_mapping.sha256 $Z/precompiled_sepolicy.system_ext_sepolicy_and_mapping.sha256
cp --remove-destination $Q/product_sepolicy_and_mapping.sha256 $Z/precompiled_sepolicy.product_sepolicy_and_mapping.sha256
# LineageOS 24 files that its own session keeps changing: use the versions tested on the phone in test7 (~/oneui9/pin, made by scripts/s2-pin.sh)
(cd $W/pin/vendor && find . -type f) | while read f; do cp --remove-destination $W/pin/vendor/$f $V/$f; done; cp --remove-destination $W/pin/fstab $W/build/fstab
# composer: the planes can't scale, so only the scaled layer goes to the GPU, not all of them (camera, app opening/closing); 2026-12-25: rejected frames 75 % -> 0
# only here, after the pinned vendor files: written earlier these lines are overwritten (test26's first build)
[ -z "$GMS" ] || { sed -i '/^ro.setupwizard.mode=/d' $V/build.prop; grep -q '^ro.setupwizard.mode=OPTIONAL' $Y/product/etc/build.prop; }
grep -q '^persist.vendor.j3.mfc=' $V/build.prop || echo persist.vendor.j3.mfc=1 >> $V/build.prop
[ -z "$TESTER" ] || echo ro.vendor.j3.tester=1 >> $V/build.prop
grep -q '^vendor.hwc.drm.scale_with_gpu=' $V/build.prop || echo 'vendor.hwc.drm.scale_with_gpu=1' >> $V/build.prop
# Samsung camera: pictures of 2048x1536 need the whole sensor (s2-samsungcam.sh); must come after the pinned build.prop
# SupportHardKeyNavigationBar: Samsung's own mode for phones with physical keys (launcher keeps 15 dp instead of 48 dp free below the dock)
# VOLUME_PANEL_POSITION left: Samsung's own switch for phones with the volume keys on the left side (System UI: VOLUME_LEFT_DISPLAY_VOLUME_DIALOG)
# the J3's flat screen: no camera hole to animate around; corner value 3.5 -> 1.0: status bar side space (10-r)*r-1 = 8 dp instead of 22. Never remove or empty CORNER_ROUND: System UI parses it unchecked and crashes
F=$Y/etc/floating_feature.xml; [ $(grep -c 'SYSTEMUI_CONFIG_CORNER_ROUND>3.5<' $F) = 1 ] && [ $(grep -c '<SEC_FLOATING_FEATURE_LOCKSCREEN_CONFIG_PUNCHHOLE_VI>.*</SEC_FLOATING_FEATURE_LOCKSCREEN_CONFIG_PUNCHHOLE_VI>' $F) = 1 ]
sed -E '/<SEC_FLOATING_FEATURE_LOCKSCREEN_CONFIG_PUNCHHOLE_VI>/d; s/SupportLightNavigationBar\|SupportCustomBgColor/SupportLightNavigationBar|SupportHardKeyNavigationBar|SupportCustomBgColor/; s/(SYSTEMUI_CONFIG_CORNER_ROUND>)3\.5</\11.0</; s#^( *)(<SEC_FLOATING_FEATURE_AUDIO_CONFIG_VOLUMEMONITOR_STAGE>)#\1<SEC_FLOATING_FEATURE_AUDIO_CONFIG_VOLUME_PANEL_POSITION>left</SEC_FLOATING_FEATURE_AUDIO_CONFIG_VOLUME_PANEL_POSITION>\n\1\2#' $F > $W/build/ff.xml; [ $(grep -c 'VOLUME_PANEL_POSITION>left<' $W/build/ff.xml) = 1 ]; cp --remove-destination $W/build/ff.xml $F; chmod 644 $F; python3 -I -c 'import sys,xml.dom.minidom as m; m.parse(sys.argv[1])' $F
sed -i '/^ro\.product\.vendor\.model=/d' $V/build.prop   # vendor model from the bootloader too (j3model.rc); the pinned build.prop brought its own
grep -q '^debug.j3cam.full=' $V/build.prop || echo 'debug.j3cam.full=1' >> $V/build.prop
bash $S/s2-smooth9.sh $V $W/build/fstab
cat $P/plat_file_contexts $X/system_ext_file_contexts $Q/product_file_contexts $Z/vendor_file_contexts > $W/build/fc
# 6a. Mesa: the fading list edges of Samsung's apps blend on the GPU instead of reading the picture back (src/fade, 7 times faster, same picture)
cp --remove-destination ~/oneui9/agents/fade/libgallium_dri.early2.so $V/lib64/libgallium_dri.so; chmod 644 $V/lib64/libgallium_dri.so
# 6b. apps compiled on the PC (smoothness, no visual change)
# drawing library: an icon that is hidden or outside the picture no longer makes its window draw every frame for ever (src/hwui/vdonce.py)
python3 -I $S/../src/hwui/vdonce.py $Y/lib64/libhwui.so $W/build/libhwui.so; python3 -I $S/../src/hwui/strips.py $W/build/libhwui.so $W/build/libhwui2.so ~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin; mv $W/build/libhwui2.so $W/build/libhwui.so   # a stretched list without the extra full-screen layer (src/hwui/strips.c)
# shadows of a stretched page stay cheap (src/hwui/shadowscale.py); Samsung's rounded corners are drawn once and reused, 28 apps (src/hwui/corners.c)
python3 -I $S/../src/hwui/shadowscale.py $W/build/libhwui.so $W/build/libhwui2.so; python3 -I $S/../src/hwui/corners.py $W/build/libhwui2.so $W/build/libhwui.so ~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin
cp --remove-destination $W/build/libhwui.so $Y/lib64/libhwui.so; chmod 644 $Y/lib64/libhwui.so
# Launcher: no drawing of what the opening app hides, no wallpaper zoom behind the blurred app drawer (src/dexpatch/launcher1.py; made from exactly this APK, compiled code from s2-appimg.sh)
A=$Y/priv-app/TouchWizHome_2017/TouchWizHome_2017.apk; [ "$(sha256sum $A | cut -d' ' -f1)" = "$(cat ~/oneui9/agents/smooth/launcher/in.sha256)" ] || { echo "FAIL: launcher changed, make the patched APK again"; exit 1; }
cp --remove-destination ~/oneui9/agents/smooth/launcher/TouchWizHome_2017.apk $A; chmod 644 $A
# Settings: the rounded corners of the app lists are kept instead of made again for every frame (src/dexpatch/settings1.py; made from exactly this APK, compiled code from s2-dexopt.sh and s2-appimg.sh)
A=$Y/priv-app/SecSettings/SecSettings.apk; [ "$(sha256sum $A | cut -d' ' -f1)" = "$(cat ~/oneui9/agents/smooth/settings/in.sha256)" ] || { echo "FAIL: Settings changed, make the patched APK again (src/dexpatch/settings1.py)"; exit 1; }
cp --remove-destination ~/oneui9/agents/smooth/settings/SecSettings.apk $A; chmod 644 $A
# System UI: two bug-report helpers off (call stack on every fade); its compiled code comes from s2-appimg.sh
python3 -I $S/sysui-nodebug.py $Y/system_ext/priv-app/SystemUI/SystemUI.apk $W/build/SystemUI.nd; cp --remove-destination $W/build/SystemUI.nd $Y/system_ext/priv-app/SystemUI/SystemUI.apk; rm $W/build/SystemUI.nd; chmod 644 $Y/system_ext/priv-app/SystemUI/SystemUI.apk
# Quick panel: the edge fade is drawn only where it fades (src/dexpatch/FadeMask2.smali and fade2.sh: small offscreen strips instead of one as large as the screen, same picture). Made from exactly this APK; compiled code: logs-phone/run15/su19.sh
A=$Y/system_ext/priv-app/SystemUI/SystemUI.apk; [ "$(sha256sum $A | cut -d' ' -f1)" = "$(cat ~/oneui9/agents/smooth/sysui/in.sha256)" ] || { echo "FAIL: System UI changed, make the patched APK again (src/dexpatch)"; exit 1; }
cp --remove-destination ~/oneui9/agents/smooth/sysui/SystemUI.apk $A; chmod 644 $A
# NFC: don't wait for Samsung's extension app (SecNfc, not in this image, 50 MB of memory); without this NFC never switches on
A=$Y/app/NfcRROverlayDefault/NfcRROverlayDefault.apk; D=$S/../src/dexpatch; unzip -p $A resources.arsc > $W/build/nfc.arsc; python3 -I $D/arscbool.py $W/build/nfc.arsc $W/build/nfc2.arsc 7f020003=0
python3 -I $D/apkput.py $A resources.arsc $W/build/nfc2.arsc $W/build/nfc.apk; cp --remove-destination $W/build/nfc.apk $A; chmod 644 $A
bash $S/../logs-phone/smooth/ready/s2-dexopt.sh $Y
bash $S/../logs-phone/smooth/ready/s2-appimg.sh $Y
bash $S/../logs-phone/smooth/ready/s2-services-speed.sh $Y
# DeX line in Settings: after the check of the compiled apps, since only a menu file changes (compiled code depends on classes*.dex only; compared here)
A=$Y/priv-app/SecSettings/SecSettings.apk; D=$S/../src/dexpatch; P=com.samsung.android.settings.multidevices; unzip -p $A res/xml/sec_multi_devices.xml > $W/build/md.xml
python3 -I $D/axmlval.py $W/build/md.xml $W/build/md2.xml controller $P.dex.DexModePreferenceController $P.quickshare.QuickShareLinkSharePreferenceController && python3 -I $D/apkswap.py $A res/xml/sec_multi_devices.xml $W/build/md2.xml $W/build/ss2.apk || { echo 'FAIL: DeX in Settings'; exit 1; }
# "Motion smoothness" (60 Hz panel; user, 2026-12-31) and "Navigation type" (real buttons, no bar on the screen): lines taken out of the page
unzip -p $A res/xml/sec_display_settings.xml > $W/build/ds.xml; python3 -I $D/axmldel.py $W/build/ds.xml $W/build/ds2.xml sec_high_refresh_rate navigation_Bar && python3 -I $D/apkswap.py $W/build/ss2.apk res/xml/sec_display_settings.xml $W/build/ds2.xml $W/build/ss3.apk && mv $W/build/ss3.apk $W/build/ss2.apk || { echo 'FAIL: display page in Settings'; exit 1; }
# no fingerprint reader and no face unlock on the J3: Settings asks for two features by name, the names are changed (same length, checksum of the code kept)
python3 -I $D/crcstr.py $W/build/ss2.apk $W/build/ss3.apk android.hardware.fingerprint android.hardware.fingerprins android.hardware.biometrics.face android.hardware.biometrics.facd && mv $W/build/ss3.apk $W/build/ss2.apk || { echo 'FAIL: biometrics in Settings'; exit 1; }
X=com.samsung.android.settings; swp(){ python3 -I $D/apkswap.py $W/build/ss2.apk res/xml/$1.xml $W/build/x2.xml $W/build/ss3.apk && mv $W/build/ss3.apk $W/build/ss2.apk; }; get(){ unzip -p $W/build/ss2.apk res/xml/$1.xml > $W/build/x1.xml; }
{ get sec_security_settings_picker; python3 -I $D/axmldel.py $W/build/x1.xml $W/build/x2.xml key_face_menu key_fingerprint_menu key_about_unlock_biometrics fingerprint_category && swp sec_security_settings_picker
get sec_biometrics_settings; python3 -I $D/axmldel.py $W/build/x1.xml $W/build/x2.xml silent_lock finger_scanner key_about_unlock_biometrics && swp sec_biometrics_settings
get sec_setup_security_settings_picker; python3 -I $D/axmldel.py $W/build/x1.xml $W/build/x2.xml unlock_set_face unlock_set_fingerprint && swp sec_setup_security_settings_picker; } || { echo 'FAIL: biometrics pages in Settings'; exit 1; }
# sound: "Sound quality and effects" and "Separate app sound" open apps that are not in the image (and the J3 has no Dolby or SoundAlive effects)
for x in as_sound_settings_v2 as_sound_vibration_settings_v2; do get $x; python3 -I $D/axmldel.py $W/build/x1.xml $W/build/x2.xml sound_effect multi_sound && swp $x || { echo 'FAIL: sound page in Settings'; exit 1; }; done
# SmartThings: the app is not in the image
get sec_multi_devices; python3 -I $D/axmlval.py $W/build/x1.xml $W/build/x2.xml controller $X.multidevices.smartthings.SmartThingsPreferenceController $X.multidevices.quickshare.QuickShareLinkSharePreferenceController && swp sec_multi_devices || { echo 'FAIL: SmartThings in Settings'; exit 1; }
[ "$(unzip -v $A 'classes*.dex' | awk '/classes/{print $7,$8}')" = "$(unzip -v $W/build/ss2.apk 'classes*.dex' | awk '/classes/{print $7,$8}')" ] || { echo "FAIL: Settings code changed"; exit 1; }
cp --remove-destination $W/build/ss2.apk $A; chmod 644 $A
python3 -I $D/framelog.py $Y/framework   # no list of callers in the log for every frame rate request (checksum kept, so after the checks of the compiled apps)
# blurred buttons and tab bars inside apps: captured and blurred at 1/2 or 1/4 size, with Samsung's own scale setting (checksum kept as well)
python3 -I $D/canvasblur.py $Y/framework/framework.jar $W/build/fw.jar && cp --remove-destination $W/build/fw.jar $Y/framework/framework.jar && chmod 644 $Y/framework/framework.jar && rm $W/build/fw.jar || { echo 'FAIL: canvas blur'; exit 1; }
# features the J3 does not have, declared by the donor: eSIM, wireless charging, on-device Gemini of the S24 FE (Play services and the Play Store read these)
rm -f $Y/etc/permissions/com.sec.feature.wirelesscharger_authentication.xml $Y/product/etc/sysconfig/google_aicore_LSI_S5E9945.xml $Y/product/etc/sysconfig/sysconfig_gemini.xml
for x in $Y/etc/permissions/privapp-permissions-com.samsung.euicc.mep.xml $Y/etc/permissions/privapp-permissions-com.samsung.euicc.xml; do sed '/<feature name="android.hardware.telephony.euicc/d' $x > $W/build/eu.xml; python3 -I -c 'import sys,xml.dom.minidom as m; m.parse(sys.argv[1])' $W/build/eu.xml || { echo "FAIL: $x"; exit 1; }; cp --remove-destination $W/build/eu.xml $x; chmod 644 $x; done
! grep -rqE '<feature name="[^"]*(euicc|AICORE|GEMINI)' $Y/etc/permissions $Y/etc/sysconfig $Y/product/etc $Y/system_ext/etc || { echo 'FAIL: false features'; exit 1; }
# Galaxy AI and S24 FE hardware the J3 does not have: switched off (user, 2026-12-26). Blur, colours and animations are protected in flags.py
f=$(mktemp); python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/src/lean/flags.py $Y/etc/floating_feature.xml > $f && [ $(grep -c '<SEC_FLOATING' $f) -gt 180 ] && grep -q 'GRAPHICS_SUPPORT_CAPTURED_BLUR>TRUE' $f && grep -q 'GRAPHICS_SUPPORT_PARTIAL_BLUR>TRUE' $f || { echo 'FAIL: feature switches (src/lean/flags.py)'; exit 1; }
cp --remove-destination $f $Y/etc/floating_feature.xml; rm $f; chmod 644 $Y/etc/floating_feature.xml
# camera libraries no app, jar or other library in the image names (AI filters, food mode, ...)
python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/src/lean/camlibs.py $Y delete
# dialer codes *#06#, *#1234#, *#0228#, *#0*#: the list belongs to Samsung's country package, ours is made here
python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/src/lean/keystrings.py $Y $Y/app/DRParser/DRParser.apk
# Wi-Fi: no full debug log at every scan (uses the processor with the screen off too)
sed -i 's# -dd# #' $V/etc/init/android.hardware.wifi.supplicant-service.rc; ! grep -q -- '-dd' $V/etc/init/android.hardware.wifi.supplicant-service.rc
# Android writes storage.xml again after the start: turn it into text again and again, or TWRP hangs after a crash (seen 2026-12-26). "sleep" never wakes the phone
cat > $V/bin/o9abxl.sh <<'E3'
while sleep 300; do /vendor/bin/o9abx /data/system/storage.xml; done
E3
chmod 755 $V/bin/o9abxl.sh
# code of the quick panel stays in memory too (list made on the phone, 2026-12-26)
cat /mnt/e/Home/AI/LOS_J3/oneui9/src/pin/o9pin.panel.txt >> $V/etc/o9pin.txt
# 7. owners/modes/capabilities as in the original images
python3 -I - $R $W/meta > $W/build/fscfg <<'P'
import os,sys
R,M=sys.argv[1:]; m={}
def rd(n,f):
  for l in open(f'{M}/{n}.tsv'):
    a=l.rstrip('\n').split('\t'); k=f(a[0]); 
    if k is not None: m[k]=a[1:5]
rd('sys',lambda p:p); rd('los',lambda p:p if p.startswith('system/vendor') or p in('vendor','product') else None); rd('prod',lambda p:'system/product' if p=='.' else 'system/product/'+p)
miss=0
for d,ds,fs in os.walk(R):
  for x in [d]+[os.path.join(d,y) for y in fs+[z for z in ds if os.path.islink(os.path.join(d,z))]]:
    k=os.path.relpath(x,R); a=m.get(k)
    if a is None:
      miss+=1; a=['0','2000' if '/bin' in k else '0','755' if os.path.isdir(x) or '/bin/' in k else '644','0x0']; print('default',k,file=sys.stderr)
    print('' if k=='.' else k,a[0],a[1],a[2],'capabilities='+a[3])
P
