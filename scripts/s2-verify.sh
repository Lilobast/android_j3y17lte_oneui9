#!/bin/bash
# Hard checks on the finished images. Any FAIL = never flash.
K=${K:-pf83}; W=~/oneui9; B=$W/build; M=$W/mnt/chk; S=/mnt/e/Home/AI/LOS_J3; bad=0
ok(){ if eval "$2" >/dev/null 2>&1; then echo "PASS $1"; else echo "FAIL $1"; bad=1; fi; }
mkdir -p $M; sudo modprobe erofs; sudo mount -o ro,loop -t erofs $B/system.img $M || exit 1; V=$M/system/vendor
P=~/los24/vendor/samsung/j3y17lte/proprietary/vendor/etc/wifi
sudo test -f $V/etc/wifi/mx && echo "PASS Wi-Fi firmware marker" || { echo "FAIL Wi-Fi firmware marker"; bad=1; }
n=0; m=0; while read -r f; do n=$((n+1)); sudo cmp -s $P/$f $V/etc/wifi/$f || { m=$((m+1)); echo "  differs: $f"; }; done < <(cd $P; find . -type f)
[ $m = 0 -a $n -gt 20 ] && echo "PASS Wi-Fi firmware: $n files identical to LOS 24" || { echo "FAIL Wi-Fi firmware ($m of $n)"; bad=1; }
sudo python3 -I $W/meta/d.py $M $B/img.tsv
python3 -I - $W/meta $B/img.tsv <<'Q' || bad=1
import sys
M,I=sys.argv[1:]; rd=lambda p:{a[0]:a[1:] for a in (l.rstrip('\n').split('\t') for l in open(p))}
img=rd(I); s=rd(M+'/sys.tsv'); p=rd(M+'/prod.tsv'); l=rd(M+'/los.tsv'); e=[]; lab=[]
for k,v in img.items():
  if k in('vendor','product','system/vendor'): o=l.get(k)
  elif k.startswith('system/vendor/'): o=l.get(k)
  elif k=='system/product': o=p['.']
  elif k.startswith('system/product/'): o=p.get(k[15:])
  else: o=s.get(k)
  if not o: print('  new file:',k,*v); continue
  if v[:4]!=o[:4]: e.append((k,v[:4],o[:4]))
  if v[4]!=o[4]: lab.append((k,v[4],o[4]))
print('PASS' if not e else 'FAIL','owner/mode/capabilities:',len(img),'files,',len(e),'differ',e[:6])
print('INFO labels that differ:',len(lab),lab[:6]); sys.exit(bool(e))
Q
ok "no EFS/CPEFS in fstab" "! sudo grep -v '^#' $V/etc/fstab.samsungexynos7570 | grep -qiE 'efs'"
ok "write guard present" "sudo grep -q setro $V/bin/oneui9-roguard.sh && sudo grep -q roguard $V/etc/init/oneui9.rc"
ok "no init action touches efs" "! sudo grep -rhE '^\s*(mkdir|chown|chmod|copy|write|mount|restorecon|rm|symlink|exec)[a-z_]*\s.*(/|\s)(sec_)?(cp)?efs(/|\s|\$)' $M/system/etc/init $M/system/system_ext/etc/init $V/etc/init"
ok "no reboot_on_failure left" "! sudo grep -rqE '^\s+reboot_on_failure' $M/system/etc/init $M/system/system_ext/etc/init $V/etc/init"
ok "libui accepts mapper 2.1 (3 patched checks)" "[ \$(sudo xxd -p -c 4 $M/system/lib64/libui.so | grep -c '^1ffc1f71') = 3 -a \$(sudo xxd -p -c 4 $M/system/lib64/libui.so | grep -c '^1f8c0071') = 0 ]"
ok "video codecs: patched libui present and mounted at start" "[ \$(sudo sha256sum $M/system/etc/o9-libui-swcodec.so | cut -c1-16) = 06e77ff491faf5c9 -a \$(sudo grep -c 'o9-libui-swcodec.so /apex/com.android.media.swcodec/lib64/libui.so bind' $M/system/vendor/etc/init/oneui9.rc) = 1 ]"
for k in enc dec; do ok "video $k: chip version present and mounted at start" "sudo cmp $M/system/etc/o9-avc$k.so $S/oneui9/out/avc/libcodec2_soft_avc$k.so && [ \$(sudo grep -c 'o9-avc$k.so /apex/com.android.media.swcodec/lib64/libcodec2_soft_avc$k.so bind' $M/system/vendor/etc/init/oneui9.rc) = 1 ]"; done
ok "video chip: firmware right, switched on after the start only" "sudo sha256sum $V/firmware/mfc_fw.bin | grep -q ^c405d35ca81a31d9 && sudo grep -B2 'parameters/hrvc 1' $M/system/vendor/etc/init/oneui9.rc | grep -q 'boot_completed=1 && property:persist.vendor.j3.mfc=1' && sudo grep -q ^persist.vendor.j3.mfc=1 $V/build.prop"
[ -z "$TESTER" ] || ok "tester image: adb asks, no root shell on USB, timer stops once Android is up" "! sudo grep -rq 'start j3sh' $M/system/vendor/etc/init $M/system/etc/init && sudo grep -q ^ro.vendor.j3.tester=1 $V/build.prop && sudo grep -q 'j3_bringup/parameters/timer 0' $M/system/vendor/etc/init/oneui9.rc && ! sudo grep -rq ^ro.adb.secure=0 $M/system/build.prop $M/system/product/etc/build.prop $M/system/system_ext/etc/build.prop"
ok "layout: physical keys mode for the launcher" "[ \$(sudo grep -c 'NAVIGATION_BAR_THEME>.*SupportHardKeyNavigationBar' $M/system/etc/floating_feature.xml) = 1 ]"
ok "layout: volume slider on the left" "[ \$(sudo grep -c 'VOLUME_PANEL_POSITION>left<' $M/system/etc/floating_feature.xml) = 1 ]"
ok "Bluetooth: gate lifts its lock when it is done" "sudo grep -q 'gate: lock lifted' $V/bin/oneui9-btgate.sh"
ok "sleep follows the SIM card" "[ \$(sudo grep -c 'j3_modem/parameters/stay_awake' $V/etc/init/j3ril.rc) = 6 ]"
ok "layout: no camera hole, flat corners" "sudo grep -q 'SYSTEMUI_CONFIG_CORNER_ROUND>1.0<' $M/system/etc/floating_feature.xml && ! sudo grep -q PUNCHHOLE_VI $M/system/etc/floating_feature.xml"
ok "layout: room below the shade buttons and the dock" "(for x in 'screenui 14.0' 'screen 16.0'; do set -- \$x; sudo cp $M/system/product/overlay/O9\$1/O9\$1.apk $B/o9lay.apk; sudo chmod 644 $B/o9lay.apk; ~/los24/out/host/linux-x86/bin/aapt2 dump resources $B/o9lay.apk | grep -qE \"^ +\\(\\) \$2\" || exit 1; done)"
ok "front camera: no dynamic field of view" "[ \$(sudo grep -c 'SUPPORT_FRONT_CAMERA_DYNAMIC_FOV\" value=\"false\"' $M/system/cameradata/camera-feature.xml) = 1 ]"
ok "camera and gallery: libOpenCL.so on the vendor library list" "[ \"\$(sudo cat $M/system/vendor/etc/public.libraries.txt)\" = libOpenCL.so ] && grep -qP '^system/vendor/etc/public\\.libraries\\.txt\\t0\\t0\\t644\\t.*u:object_r:vendor_configs_file:s0\$' $B/img.tsv"
ok "composer: scaled layers alone go to the GPU" "[ \$(sudo grep -c '^vendor.hwc.drm.scale_with_gpu=1$' $V/build.prop) = 1 ]"
ok "model name from the bootloader" "sudo grep -q 'setprop ro.product.model .{ro.boot.em.model:-SM-J330F}' $M/system/etc/init/j3model.rc && ! sudo grep -qE '^ro.product.([a-z_]+.)?model=' $M/system/build.prop $M/system/product/etc/build.prop $M/system/system_ext/etc/build.prop $V/build.prop $V/odm/etc/build.prop"
ok "no 32-bit ABI advertised" "! sudo grep -rhE 'abilist(32)?=.*armeabi' $M/system/build.prop $V/build.prop $V/odm/etc/build.prop"
python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-audit.py || bad=1
ok "PERSISTENT is not used" "! sudo grep -rqE '^ro.frp.pst=|by-name/PERSISTENT' $M/system/build.prop $M/system/product/etc/build.prop $M/system/system_ext/etc/build.prop $V/build.prop $V/etc/init $M/system/etc/init"
ok "apps draw with OpenGL, not Vulkan" "sudo grep -q ^debug.hwui.renderer=skiagl $V/build.prop && sudo grep -q ^ro.hwui.use_vulkan=false $V/build.prop"
ok "64-bit app compiler selected" "sudo grep -q ^dalvik.vm.dex2oat64.enabled=true $V/build.prop"
ok "Knox Guard app left out" "! sudo test -e $M/system/priv-app/KnoxGuard"
sudo python3 -I $S/oneui9/logs-phone/smooth/ready/verify-services.py $M/system/framework ~/oneui9/s24fe/fs/system/system/framework && echo "PASS Knox Guard service start skipped, checksum kept" || { echo "FAIL services.jar"; bad=1; }
ok "Android's core is fully compiled" "(cd ~/oneui9/agents/smooth/services && sudo cmp $M/system/framework/oat/arm64/services.odex services.odex && sudo cmp $M/system/framework/oat/arm64/services.vdex services.vdex) && ! sudo test -e $M/system/framework/oat/arm64/services.art"
ok "launcher and Settings are compiled" "[ \$(for x in TouchWizHome_2017/oat/arm64/TouchWizHome_2017 SecSettings/oat/arm64/SecSettings; do sudo cat $M/system/priv-app/\$x.odex | python3 -I $S/oneui9/logs-phone/smooth/tools/oatkv.py -s /dev/stdin; done | grep -c ' speed ') = 2 ]"
ok "screen shape overlays present and allowed" "sudo test -s $M/system/product/overlay/O9screen/O9screen.apk && sudo test -s $M/system/product/overlay/O9screenui/O9screenui.apk && sudo grep -q org.j3.oneui9.screenui $M/system/etc/sysconfig/allowed-system-preload-apps.xml"
ok "setup overlay present and allowed" "sudo test -s $M/system/product/overlay/O9setup/O9setup.apk && sudo grep -q org.j3.oneui9.setup $M/system/etc/sysconfig/allowed-system-preload-apps.xml && [ \$(sudo grep -c '/system/bin/settings put' $V/etc/init/oneui9.rc) = $([ -n "$GMS" ] && echo 2 || echo 4) ]"
[ -z "$GMS" ] || ok "Play services, stores and setup wizard present, wizard switched on" "sudo test -s $M/system/product/apex/com.google.android.gmssystem.prodvic.apex && sudo test -s $M/system/product/priv-app/Phonesky/Phonesky.apk && sudo test -s $M/system/priv-app/GalaxyApps_OPEN/GalaxyApps_OPEN.apk && sudo test -s $M/system/system_ext/priv-app/SetupWizard/SetupWizard.apk && ! sudo grep -q '^ro.setupwizard.mode' $V/build.prop && sudo test -s $V/bin/oneui9-setupguard.sh && sudo grep -q 'oneui9-setupguard.sh' $V/etc/init/oneui9.rc"
[ -z "$GMS" ] || ok "Samsung's setup app is compiled" "[ \$(for x in priv-app/SecSetupWizard_Global/oat/arm64/SecSetupWizard_Global; do sudo cat $M/system/\$x.odex | python3 -I $S/oneui9/logs-phone/smooth/tools/oatkv.py -s /dev/stdin; done | grep -c ' speed ') = 1 ]"
ok "no fingerprint or face line on the setup's lock page" "sudo cat $M/system/priv-app/SecSettings/SecSettings.apk > $B/chk.apk && ~/los24/out/host/linux-x86/bin/aapt2 dump xmltree --file res/xml/sec_setup_security_settings_picker.xml $B/chk.apk > $B/chk.txt && grep -q unlock_set_pin $B/chk.txt && ! grep -A3 'E: com' $B/chk.txt | grep -qE 'unlock_set_(face|fingerprint)'"
ok "dialer, contacts and messages apps" "for x in SamsungMessages SamsungDialer SamsungContacts SamsungInCallUI; do sudo test -s $M/system/priv-app/\$x/\$x.apk || exit 1; done"
ok "no-calls and Wi-Fi overlays present and allowed" "for x in notel wifi; do sudo test -s $M/system/product/overlay/O9\$x/O9\$x.apk && sudo grep -q org.j3.oneui9.\$x $M/system/etc/sysconfig/allowed-system-preload-apps.xml || exit 1; done"
ok "J3 brightness overlay present, allowed and right" "sudo cp $M/system/product/overlay/O9hw/O9hw.apk $B/o9hw.apk && sudo chown \$(id -u) $B/o9hw.apk && ~/los24/out/host/linux-x86/bin/aapt2 dump resources $B/o9hw.apk > $B/o9hw.txt && grep -A1 config_screenBrightnessExtendedMaximum $B/o9hw.txt | grep -q ' 255\$' && grep -q '\[0, 255\]' $B/o9hw.txt && grep -A1 'config_screenBrightnessSettingMinimum\$' $B/o9hw.txt | grep -q ' 10\$' && sudo grep -q 'org.j3.oneui9.hw\"' $M/system/etc/sysconfig/allowed-system-preload-apps.xml"
ok "no compass declared; fingerprint stays (System UI crashes without it)" "! sudo grep -rqE 'name=\"android.hardware.sensor.compass\"' $M/system/etc/permissions $V/etc/permissions && sudo test -s $M/system/etc/permissions/android.hardware.fingerprint.xml"
ok "charging flags of the S24 FE gone, flags file intact" "! sudo grep -qE 'FEATURE_BATTERY_SUPPORT_(HV|WIRELESS|BSOH|PASS|LONGLIFE_FORCE)' $M/system/etc/floating_feature.xml && sudo python3 -I -c \"import xml.dom.minidom as m;assert len(m.parse('$M/system/etc/floating_feature.xml').getElementsByTagName('*'))>200\""
ok "file transfer over USB is the default once the phone is unlocked" "sudo grep -q 'svc usb setScreenUnlockedFunctions mtp' $V/bin/o9apps.sh"
ok "compositor: blur strengths rounded, cards without a second picture, moving background without a copy" "python3 -I $(dirname "$(readlink -f "$0")")/../src/sfblur/sfblur.py --check $M/system/bin/surfaceflinger"
ok "Developer options loop fix, USB debugging question again after the unlock" "sudo grep -q '^setprop logd.logpersistd.enable true' $V/bin/o9apps.sh && sudo grep -q 'ctl.restart adbd' $V/bin/o9apps.sh"
ok "kept window pictures are off (camera needs the memory)" "sudo grep -q 'ion_cma_keep/parameters/keep_mb 0' $V/etc/init/oneui9.rc"
ok "higher speeds only after the start, off again after two crashes, a normal restart does not count" "sudo grep -q 'o9speed.bad' $V/bin/o9apps.sh && sudo grep -A2 '^on shutdown' $V/etc/init/oneui9.rc | grep -q o9speed.try && sudo grep -q 'logpersistd.enable).* = true . && exit 0' $V/bin/o9apps.sh"
ok "camera app is installed at the first start" "sudo test -s $V/bin/o9apps.sh && sudo grep -q o9apps.sh $V/etc/init/oneui9.rc"
ok "only Samsung's camera app, front camera feature" "! sudo test -e $M/system/product/app/Aperture && sudo test -s $M/system/priv-app/SamsungCamera/SamsungCamera.apk && sudo test -s $V/etc/permissions/android.hardware.camera.front.xml"
ok "sound: fast output with 4 buffers" "sudo python3 -I -c \"import struct,sys; sys.exit(open('$V/lib64/hw/audio.primary.universal7570.so','rb').read().count(struct.pack('<7I',2,48000,256,4,0,1023,1536))!=1)\""
ok "dialer code list and the app that shows *#06#" "sudo test -s $M/system/etc/SM-J330FN_keystrings.dat && sudo test -s $M/system/priv-app/serviceModeApp_FB/serviceModeApp_FB.apk"
ok "sleep keeps the memory bridges on" "grep -aq 'j3-pm: bridge' $W/build/boot/kernel || grep -aq 'j3-pm: bridge' ~/oneui9/kernel/out-all/Image-on"
ok "torch and camera libraries, camera files" "sudo cmp $V/lib64/camera.device-impl.lineage.so ~/oneui9/torch/camera.device-impl.lineage.so && sudo cmp $V/lib64/hw/camera.universal7570.so ~/oneui9/agents/cam/hal/camera.universal7570.so && (for f in firmware/fimc_is_lib.bin firmware/setfile_3l2.bin firmware/setfile_5e3.bin etc/media_profiles_V1_0.xml bin/j3cam-test; do sudo test -s $V/\$f || exit 1; done)"
ok "Samsung camera, gallery, video player: direct preview, compiled, libraries, J3 settings" "sudo cmp $M/system/priv-app/SamsungCamera/SamsungCamera.apk ~/oneui9/scr/scp/SamsungCamera.apk && (for e in odex vdex art; do sudo cmp $M/system/priv-app/SamsungCamera/oat/arm64/SamsungCamera.\$e ~/oneui9/agents/cam/samsung/out/SamsungCamera.\$e || exit 1; done) && ! cmp -s ~/oneui9/agents/cam/samsung/out/SamsungCamera.odex ~/oneui9/s24fe/fs/system/system/priv-app/SamsungCamera/oat/arm64/SamsungCamera.odex && [ \$(sudo find $M/system/lib64 -maxdepth 1 -name '*.camera.samsung.so' | wc -l) = 69 ] && sudo test -s $M/system/priv-app/SamsungGallery2018/SamsungGallery2018.apk && sudo test -s $M/system/priv-app/SamsungVideoPlayer/SamsungVideoPlayer.apk && sudo grep -q 2048x1536 $M/system/cameradata/camera-feature.xml && sudo grep -qE 'CAMID_WIDE>0<' $M/system/etc/floating_feature.xml && sudo grep -q ^debug.j3cam.full=1 $V/build.prop"
[ -n "$RIL" ] || ok "no modem programs, radio services or telephony features" "[ -z \"\$(sudo find $V -name 'cbd' -o -name 'rild*' -o -name '*j3-ril*' -o -name '*radio-compat*' -o -name 'android.hardware.radio*' -o -name 'android.hardware.telephony*')\" ] && ! sudo grep -rqE 'j3\.ril|cpboot-daemon|/efs' $V/build.prop $V/etc/init"
ok "modem services are off" "[ \$(sudo grep -h -A1 -E '^service (at_distributor|SMD-daemon|DR-daemon|BCS-daemon|imsd) ' $M/system/etc/init/init.rilcommon.rc $M/system/etc/init/init.rilchip.slsi.rc $M/system/etc/init/imsd.rc | grep -c '^ *disabled') = 5 ]"
ok "lock screen clock app present, always-on display off" "sudo test -s $M/system/priv-app/AODService_v80/AODService_v80.apk && sudo grep -q 'aod_mode 0' $V/etc/init/oneui9.rc"
ok "Wi-Fi address script present" "sudo cmp $V/bin/oneui9-wifimac.sh $S/oneui9/scripts/s2-wifimac.sh"
ok "NFC doesn't wait for the extension app; quick panel edge fade" "sudo cat $M/system/app/NfcRROverlayDefault/NfcRROverlayDefault.apk > $B/nfcrro.apk && unzip -p $B/nfcrro.apk resources.arsc | cmp -s - $B/nfc2.arsc && sudo cmp -s ~/oneui9/agents/smooth/sysui/SystemUI.apk $M/system/system_ext/priv-app/SystemUI/SystemUI.apk"
ok "drawing library: stretched lists in 3 strips" "sudo python3 -I $(dirname "$(readlink -f "$0")")/../src/hwui/strips.py --check $M/system/lib64/libhwui.so"
ok "drawing library: cheap shadows while stretched" "sudo python3 -I $(dirname "$(readlink -f "$0")")/../src/hwui/shadowscale.py --check $M/system/lib64/libhwui.so"
ok "drawing library: rounded corners drawn once" "sudo python3 -I $(dirname "$(readlink -f "$0")")/../src/hwui/corners.py --check $M/system/lib64/libhwui.so"
ok "driver with the fast list fade" "sudo cmp -s ~/oneui9/agents/fade/libgallium_dri.early2.so $V/lib64/libgallium_dri.so && sudo grep -q j3-hw-srcover $V/lib64/libgallium_dri.so"
ok "processor shares and heap steps" "[ \$(sudo grep -c 'write /dev/cpuctl/.*/cpu.shares' $V/etc/init/oneui9.rc) = 7 ] && sudo grep -q ^dalvik.vm.heapmaxfree=24m $V/build.prop && sudo grep -q ^log.tag=W $V/build.prop"
ok "no dual-source blending (GPU errors)" "sudo grep -q ^debug.mesa.extension.override=-GL_EXT_blend_func_extended $V/build.prop"
ok "no on-screen navigation" "sudo grep -q ^qemu.hw.mainkeys=1 $V/build.prop"
s=$(sed -n '/^cat >> $V\/build.prop <<.I.$/,/^I$/p' $S/oneui9/scripts/s2-patch.sh $S/oneui9/scripts/s2-smooth9.sh | grep -E '^[a-z][a-zA-Z0-9_.]*=' | sort -u); echo "$s" | while read -r l; do sudo grep -qxF "$l" $V/build.prop || echo "$l"; done > $B/lost.txt
[ -z "$RIL" ] || { sed -i '/^ro.radio.noril=yes$/d' $B/lost.txt; ok "modem parts: program, adapter, runtime, start by themselves only telephony only with the kernel switch" "[ -x $V/bin/j3ril -a -x $V/bin/hw/j3radio -a -d $V/ril32/vendor ] && ! sudo grep -q '^ro.radio.noril' $V/build.prop && sudo grep -q '^persist.vendor.j3.ril=1' $V/build.prop && sudo grep -q 'setprop ro.radio.noril yes' $V/bin/j3ril-early.sh && ! sudo test -e $V/bin/hw/fake_radio"; }
[ -z "$GMS" ] || { sed -i '/^ro.setupwizard.mode=DISABLED$/d' $B/lost.txt; }  # taken out on purpose with GMS=1, checked above
ok "every setting of the build scripts is in vendor/build.prop ($(echo "$s" | wc -l) lines; lost: $(tr '\n' ' ' < $B/lost.txt))" "[ ! -s $B/lost.txt -a $(echo "$s" | wc -l) -gt 20 ]"
ok "sound: 64-bit HAL, amplifier and their settings" "(for f in lib64/hw/audio.primary.universal7570.so lib64/hw/audio_amplifier.universal7570.so lib64/libtfa98xx_oss.so; do sudo cmp $V/\$f ~/oneui9/sound/\$(basename \$f) || exit 1; done) && sudo test -s $V/etc/Tfa9896.cnt -a -s $V/etc/mixer_paths.xml"
ok "sound: effect lists present, all their libraries exist" "(for f in audio_effects.xml audio_effects_sec.xml; do sudo test -s $V/etc/\$f || exit 1; for l in \$(sudo grep -E '^ *<library' $V/etc/\$f | grep -oE 'lib[a-z0-9_]+\.so'); do sudo test -s $V/lib64/soundfx/\$l || exit 1; done; done)"
ok "vibration service with Samsung's extension" "sudo cmp $V/bin/hw/android.hardware.vibrator-service.legacy ~/oneui9/vibrator_seh && sudo test -s $V/etc/init/android.hardware.vibrator-service.legacy.rc -a -s $V/etc/vintf/manifest/android.hardware.vibrator-service.legacy.xml"
cp ~/oneui9/s24fe/fs/system/system/bin/bootanimation $B/ban && python3 -I /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-bootanim.py $B/ban >/dev/null
ok "logos keep their shape (only the known patch in bootanimation)" "sudo cmp $M/system/bin/bootanimation $B/ban"
ok "no loading of whole compiled files, test settings hook" "[ \$(sudo grep -cE '^dalvik.vm.madvise.(odex|vdex)file.size=0\$' $M/system/build.prop) = 2 ] && sudo cmp $V/bin/oneui9-tune.sh $S/oneui9/scripts/oneui9-tune.sh && [ \$(sudo stat -c %a%u $V/bin/oneui9-tune.sh) = 7550 ]"
ok "test9 settings: SurfaceFlinger timing, GLES 2.0, no Vulkan, driver loaded in zygote" "[ \$(sudo grep -cE '^debug.sf.(late|early|earlyGl).(sf.duration=2[05]000000|app.duration=16666666)\$' $V/build.prop) = 6 ] && sudo grep -q '^debug.sf.use_phase_offsets_as_durations=1\$' $V/build.prop && [ \"\$(sudo grep '^ro.opengles.version=' $V/build.prop)\" = ro.opengles.version=131072 ] && ! sudo grep -rqE '^(ro.hardware.vulkan|ro.zygote.disable_gl_preload)=' $V/build.prop $M/system/build.prop $M/system/product/etc/build.prop $M/system/system_ext/etc/build.prop"
ok "driver in zygote has its safety net, frame recording off" "sudo grep -A1 '^on property:init.svc.zygote=restarting' $V/etc/init/oneui9.rc | grep -q 'setprop ro.zygote.disable_gl_preload true' && sudo grep -qE '^service zygote ' $M/system/etc/init/hw/init.zygote64.rc && [ \$(sudo grep -cE 'device_config put (interaction_jank_monitor|latency_tracker) enabled false' $V/etc/init/oneui9.rc) = 2 ]"
ok "PageBoost service, pinning tool and its list, background on 2 cores" "sudo grep -q '^service pageboostd /system/bin/pageboostd' $V/etc/init/oneui9.rc && sudo test -x $M/system/bin/pageboostd && sudo cmp $V/bin/o9pin ~/oneui9/pinbin/o9pin && [ \$(sudo stat -c %a%u $V/bin/o9pin) = 7550 ] && (cat $S/oneui9/src/pin/o9pin.txt $S/oneui9/src/pin/o9pin.panel.txt | sudo cmp - $V/etc/o9pin.txt) && sudo grep -q 'pin_mb 38' $V/bin/oneui9-tune.sh && sudo grep -q 'echo 0-1 > /dev/cpuset' $V/bin/oneui9-tune.sh"
ok "allocator: snapshots and icons outside the display memory" "sudo cmp $V/lib64/hw/gralloc.exynos7570.so ~/oneui9/gralloc/new/gralloc.exynos7570.so"
ok "camera test program outside /vendor" "sudo cmp $M/system/bin/j3cam-ndk ~/oneui9/agents/cam/hal/j3cam-ndk && ! sudo test -e $V/bin/j3cam-ndk && [ \$(sudo stat -c %a%u%g $M/system/bin/j3cam-ndk) = 75502000 ]"
ok "storage.xml readable for TWRP" "sudo cmp $V/bin/o9abx ~/oneui9/agents/abxtext/abxtext && [ \$(sudo stat -c %a $V/bin/o9abx) = 755 ] && [ \$(sudo grep -c '^    exec.* /vendor/bin/o9abx /data/system/storage.xml' $V/etc/init/oneui9.rc) = 2 ]"
ok "restart goes to Android only after a finished boot" "[ \$(sudo grep -A1 -E '^on shutdown && property:(sys.boot_completed|debug.j3.twrp)=1' $V/etc/init/oneui9.rc | grep -c 'parameters/force_recovery') = 2 ]"
ok "screen recorder: input surface without the missing 32-bit service" "sudo grep -q ^debug.stagefright.c2inputsurface=-1 $V/build.prop"
ok "stand-in for missing security services" "sudo cmp $V/bin/o9nohal ~/oneui9/pinbin/o9nohal && [ \$(sudo stat -c %a%u $V/bin/o9nohal) = 7550 ] && sudo grep -q '^service o9nohal /vendor/bin/o9nohal' $V/etc/init/oneui9.rc"
ok "pinning list fits the files in the image" "sudo python3 -I $S/oneui9/src/pin/chklist.py $M $V/etc/o9pin.txt"
ok "no SurfaceFlinger offsets next to the durations (it would abort)" "! sudo grep -rqE '^(ro.surface_flinger.vsync_|debug.sf.*phase_offset_ns)' $V/build.prop $M/system/build.prop $M/system/product/etc/build.prop $M/system/system_ext/etc/build.prop"
ok "no discard, both fstabs the same" "! sudo grep -v '^#' $V/etc/fstab.samsungexynos7570 | grep -q discard && sudo cmp $V/etc/fstab.samsungexynos7570 $B/fstab"
ok "protected broadcasts app present" "sudo test -s $M/system/priv-app/O9Broadcasts/O9Broadcasts.apk && sudo grep -q org.j3.oneui9.broadcasts $M/system/etc/sysconfig/allowed-system-preload-apps.xml"
bash $S/oneui9/agents/bt/ready/verify-bt.sh $M/system || bad=1
ok "USB rules cover sec_charging,adb" "sudo grep -q 'sys.usb.config=sec_charging,adb' $M/system/etc/init/hw/init.usb.configfs.rc"
ok "no retaa/retab in libandroid_servers" "! sudo python3 -I -c \"import sys;d=open('$M/system/lib64/libandroid_servers.so','rb').read();sys.exit(0 if any(d[i:i+4] in (b'\\xff\\x0b\\x5f\\xd6',b'\\xff\\x0f\\x5f\\xd6') for i in range(0,len(d),4)) else 1)\""
ok "system.img fits SYSTEM (2785017856)" "[ $(stat -c %s $B/system.img) -le 2785017856 ]"
ok "dialer codes (*#06#): both apps present" "[ \$(sudo find $M/system/app $M/system/priv-app -name 'DRParser*.apk' -o -name 'DeviceKeystring*.apk' | wc -l) = 2 ]"
ok "camera: Samsung metering key, focus by hand" "sudo cmp $V/lib64/hw/camera.universal7570.so ~/oneui9/agents/cam/hal/camera.universal7570.so && sudo grep -aq meteringMode $V/lib64/hw/camera.universal7570.so"
ok "Galaxy AI off, blur stays" "sudo grep -q 'COMMON_DISABLE_NATIVE_AI>TRUE<' $M/system/etc/floating_feature.xml && ! sudo grep -E 'FEATURE_(GENAI_|BIXBY_|SAIV_|COMMON_SUPPORT_AI_AGENT)' $M/system/etc/floating_feature.xml | grep -qvE '>(0|None|FALSE)<' && [ \$(sudo grep -cE '(CAPTURED|PARTIAL)_BLUR>TRUE' $M/system/etc/floating_feature.xml) = 2 ]"
ok "second SIM: only declared by the start script" "sudo test -s $V/etc/j3ril/j3radio2.xml && ! sudo grep -rq 'IRadioSim/slot2' $V/etc/j3ril/manifest $V/etc/vintf"
ok "radio adapter: current build" "sudo cmp $V/bin/hw/j3radio ~/oneui9/agents/ril/m3/radio_adapter.strip"
ok "always-on display feature and S24 FE extras off" "! sudo grep -qE 'FEATURE_(FRAMEWORK_CONFIG_AOD_ITEM|LCD_SUPPORT_SELFMASK|SETTINGS_CONFIG_FCC_ID)' $M/system/etc/floating_feature.xml && sudo grep -q 'BRAND_NAME>Galaxy J3(2017)<' $M/system/etc/floating_feature.xml"
ok "wallpaper app and its library" "sudo test -s $M/system/priv-app/DressRoom/DressRoom.apk && sudo test -s $M/system/framework/saiv.jar"
ok "battery of 2400 mAh, status bar 24 dp" "grep -q 'battery.capacity\">2400<' $S/oneui9/src/power/power_profile.xml && grep -q power_profile.xml $S/oneui9/scripts/s2-overlay.sh && grep -q 'status_bar_height_portrait\">24dp<' $S/oneui9/scripts/s2-overlay.sh"
ok "no DeX, covers, always-on display, circle to search tip" "sudo cmp $M/system/priv-app/SecSettings/SecSettings.apk ~/oneui9/build/ss2.apk && sudo test -s $M/system/etc/sysconfig/oneui9-j3.xml && ! sudo ls $M/system/etc/permissions | grep -qE '^com.*feature.*(cover|aodservice)' && sudo grep -q 'touch_and_hold_to_search 0' $V/etc/init/oneui9.rc"
ok "drawing library: hidden icons do not redraw for ever" "sudo cmp $M/system/lib64/libhwui.so ~/oneui9/build/libhwui.so"
ok "launcher and System UI: this build's versions" "sudo cmp $M/system/priv-app/TouchWizHome_2017/TouchWizHome_2017.apk ~/oneui9/agents/smooth/launcher/TouchWizHome_2017.apk && sudo cmp $M/system/system_ext/priv-app/SystemUI/SystemUI.apk ~/oneui9/agents/smooth/sysui/SystemUI.apk"
ok "Super HDR and touch sensitivity not offered" "! sudo grep -qE 'FEATURE_(MMFW_SUPPORT_PHOTOHDR|SETTINGS_SUPPORT_TOUCH_SENSTIVITY_MATERIAL)' $M/system/etc/floating_feature.xml"
ok "screen modes and blue light filter: kernel part and permissions" "grep -q td4100_mdnie_apply ~/oneui9/kernel/out-all/System.map && [ \$(sudo grep -c 'chown system system /sys/class/mdnie/mdnie/' $V/etc/init/oneui9.rc) = 4 ]"
ok "kernel: ordinary task placement (no Samsung EMS)" "grep -q '^SCHED_FEAT(EMS, false)' ~/oneui9/kernel/all/kernel/sched/features.h && grep -q '^SCHED_FEAT(EXYNOS_FRT, false)' ~/oneui9/kernel/all/kernel/sched/features.h"
ok "sound catches up at once after a late buffer" "sudo grep -q 'late by %ld frames, skipped' $V/lib64/hw/audio.primary.universal7570.so"
rm -rf $B/fwc; mkdir $B/fwc; sudo cat ~/oneui9/s24fe/fs/system/system/framework/framework.jar > $B/fwc/framework.jar; python3 -I $S/oneui9/src/dexpatch/framelog.py $B/fwc > /dev/null && cp $B/fwc/framework.jar $B/fwc/fl.jar && mkdir $B/fwc/c && mv $B/fwc/fl.jar $B/fwc/c/framework.jar && sudo python3 -I $S/oneui9/src/dexpatch/framelog-check.py $B/fwc/c ~/oneui9/s24fe/fs/system/system/framework && python3 -I $S/oneui9/src/dexpatch/canvasblur.py $B/fwc/framework.jar $B/fwc/x.jar > /dev/null && sudo cmp $B/fwc/x.jar $M/system/framework/framework.jar && echo "PASS frame rate log line skipped, blurred buttons at a smaller size, checksum kept" || { echo "FAIL framework.jar"; bad=1; }; rm -rf $B/fwc
ok "Settings: app lists keep their rounded corners" "sudo cat $M/system/priv-app/SecSettings/SecSettings.apk > $B/chk.apk && unzip -p $B/chk.apk classes.dex | grep -qa j3a && sudo cmp $M/system/priv-app/SecSettings/oat/arm64/SecSettings.odex ~/oneui9/agents/smooth/odex-art/SecSettings.odex"
ok "signal strength updates of the modem are accepted" "[ \$(sudo xxd -p $V/ril32/vendor/lib/libril.so | tr -d '\n' | grep -c 002e63d04c2861d10df108084c21) = 1 ]"
ok "USB starts in file transfer mode; headphone values for left and right" "sudo grep -qE '^persist.sys.usb.config=mtp(,adb)?\$' $M/system/product/etc/build.prop && sudo grep -q 'Headphone Volume\" value=\"60 60\"' $V/etc/mixer_paths.xml && ! sudo grep -qE '\"DAC Gain\" value=\"[0-9]+\"' $V/etc/mixer_paths.xml"
ok "kernel hears the headphone jack" "grep -aq j3_codec_ready ~/oneui9/kernel/out-all/System.map"
L=$S/oneui9/agents/bootlogo/ready; H=bin/hw/android.hardware.composer.hwc3-service.j3
cp ~/los24/out/soong/.intermediates/device/samsung/j3y17lte/hwc/android.hardware.composer.hwc3-service.j3/android_vendor_arm64_armv8-a_cortex-a53/android.hardware.composer.hwc3-service.j3 $B/hwc && python3 -I $L/s2-hwclogo.py $B/hwc >/dev/null
ok "logo stays when the composer starts (only the known patch in it)" "sudo cmp $V/$H $B/hwc"
sudo umount $M
T=$S/scripts/tools/samsung_bootimg.py; rm -rf $B/c1 $B/c2; python3 -I $T unpack $B/boot-oneui9.img $B/c1 >/dev/null; python3 -I $T unpack $S/los24/out/boot-$K-los24.img $B/c2 >/dev/null
[ $K != pf83 ] || ok "boot: made from the pf83 that ran on the phone" "sha256sum $S/los24/out/boot-pf83-los24.img | grep -q ^d55628f11aea7b46"
[ -z "$DTB" ] || { python3 -I $S/los24/scripts/tools/dtbh.py unpack $B/c2/dt $B/c2/x > /dev/null; cp $DTB $B/c2/x/entry_0.dtb; python3 -I $S/los24/scripts/tools/dtbh.py pack $B/c2/x $B/c2/dt > /dev/null; }
python3 -I $S/oneui9/scripts/s2-dtb.py $B/c2/dt $B/dt.want $DT > /dev/null; [ -z "$IMAGE" ] || cp $IMAGE $B/c2/kernel
ok "boot: device tree = $K without watchdog, modem and GPS interface" "cmp $B/c1/dt $B/dt.want"
python3 -I $S/los24/scripts/tools/dtbh.py unpack $B/c1/dt $B/c1/d > /dev/null; ~/oneui9/eout/scripts/dtc/dtc -q -I dtb -O dts $B/c1/d/entry_0.dtb > $B/c1/d.dts
if [[ " $DT " == *" wdt "* ]]; then ok "boot: hardware watchdog without a software one" "test -s $B/c1/dt && grep -aq 'J3: not registered' $B/c1/kernel"
else ok "boot: no active hardware watchdog (Samsung's init would arm the wrong one)" "test -s $B/c1/d.dts && [ \$(grep -c 'watchdog@.* {' $B/c1/d.dts) = \$(grep -A1 'watchdog@.* {' $B/c1/d.dts | grep -c 'status = .disabled.') ]"; fi
echo "INFO boot: kernel bytes that differ from $K: $(cmp -l $B/c1/kernel $B/c2/kernel | wc -l), size $(stat -c %s $B/c1/kernel) vs $(stat -c %s $B/c2/kernel)"
ok "video chip: kernel has the driver" "strings $B/c1/kernel | grep -q hrvc_bus_ctrl"
ok "boot: goes to TWRP on every reset, 900 s limit, no text console" "strings $B/c1/kernel | grep -q 'j3_timeout=900 fbcon=map:1 .*force_recovery=1'"
rm -rf $B/r1 $B/r2; mkdir $B/r1 $B/r2; for i in 1 2; do (cd $B/r$i; (gzip -dc ../c$i/ramdisk 2>/dev/null || lz4 -dc ../c$i/ramdisk) | sudo cpio -idm --quiet); done
ok "boot: logo program is /init, real init unchanged and executable" "sudo cmp $B/r1/init.real $B/r2/init && sudo cmp $B/r1/init $B/oneui9-logo && [ \$(sudo stat -c %a%u%g $B/r1/init $B/r1/init.real | sort -u) = 75000 ]"
sudo rm -rf $B/r1 $B/r2
ok "TWRP and Magisk can read the version (cramfs in the first 1024 bytes)" "bash $(dirname "$(readlink -f "$0")")/../src/twrp/osinfo-check.sh $B/system.img"
ok "boot: SYSTEM is erofs in the ramdisk fstab" "gzip -dc $B/c1/ramdisk | grep -a -qE 'SYSTEM +/system +erofs'"
ok "boot: fits BOOT (33554432)" "[ $(stat -c %s $B/boot-oneui9.img) -le 33554432 ]"
[ $bad = 0 ] && echo "RESULT: all hard checks pass" || { echo "RESULT: FAILED"; exit 1; }
