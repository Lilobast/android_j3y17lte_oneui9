#!/bin/bash
# Builds the One UI 9 tree for the J3 in ~/oneui9/build/root: donor system+product+system_ext + our LOS 24 vendor. Hard links only;
# files that change are replaced (sed -i / cp --remove-destination), never written in place.
set -e
W=~/oneui9; F=$W/s24fe/fs; L=~/los24/out/target/product/j3y17lte/system; S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; R=$W/build/root; Y=$R/system
sudo rm -rf $W/build; mkdir -p $W/build
cp -al $F/system $R
# layout of our phone: everything in SYSTEM, /vendor and /product are links into it
rm $Y/product $Y/vendor; rmdir $R/product $R/vendor; ln -s /system/product $R/product; ln -s /system/vendor $R/vendor
cp -al $F/product $Y/product; bash $S/s2-vendor.sh; (cd $W/vendor-src; sha256sum --quiet -c ../vendor-src.sha256); cp -a $W/vendor-src $Y/vendor; mkdir -p $R/cpefs
# GMS=1: Google Play services and Play Store, Galaxy Store and the setup wizard, all from the donor (s2-keep-gms.txt)
# apps: keep list only
K=" $(grep -v '^#' $S/s2-keep.txt | tr '\n' ' ')$([ -z "$GMS" ] || grep -v '^#' $S/s2-keep-gms.txt | tr '\n' ' ') "
for d in $Y/app $Y/priv-app $Y/system_ext/app $Y/system_ext/priv-app $Y/product/app $Y/product/priv-app; do for a in $d/*; do case "$K" in *" $(basename $a) "*) ;; *) rm -rf "$a";; esac; done; done
for a in $K; do [ -n "$(ls -d $Y/{,system_ext/,product/}{app,priv-app}/$a 2>/dev/null)" ] || echo "keep-list name not found: $a"; done
# data only the camera, AI and preinstalled content use
rm -rf $Y/saiv $Y/cameradata $Y/hidden $Y/preload $Y/product/usr/srec $R/{dpolicy_system,sepolicy_version}
[ -n "$GMS" ] || rm -rf $Y/product/apex/com.google.android.gmssystem*
(cd $Y/etc; rm -rf mediacontextanalyzer objectremoval reflectionremoval style_transfer mfcontents mss_v* shadowremoval ailasso ailassomatting fastScanner.tflite ardoodle inpainting)
(cd $Y/lib64; ls | grep -E 'multisourcesep|sag_ai_sound|VoiceCommandEngine|voice_booster|arcsoft|dualcam|\.camera\.samsung|spenocr|tensorflow|tflite|videoeditor|photohdr|high_dynamic|MultiFrameProc|veengine|opencv|OpenCv|kumiho|sthmbc|mafpc' > $W/build/removed-libs.txt; xargs rm -rf < $W/build/removed-libs.txt)
rm -f $Y/bin/mafpc_write
# adbd of LOS 24 (accepts the PC without a dialog when ro.adb.secure=0)
rm $Y/apex/com.google.android.adbd_compressed.apex; A=$(ls $L/apex/com.android.adbd*.*apex); cp $A $Y/apex/; echo "adbd: $A"
# vendor: 64-bit only
V=$Y/vendor; rm -rf $V/lib $V/bin/boringssl_self_test32
# health: LineageOS's service + Samsung's binder extension (BatteryService crashes without it); the original stays for --charger
bash /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-health.sh; h=$V/bin/hw/android.hardware.health-service.samsung; mv $h $h.orig; cp ~/oneui9/health_seh $h; chmod 755 $h
# audio: LOS 24's 64-bit impl and silent stub driver, hosted by our own small 64-bit service (scripts/s2-audio.sh); no sound yet
[ -f ~/oneui9/audio_service64 ] || bash /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-audio.sh; cp --remove-destination ~/oneui9/audio_service64 $V/bin/hw/android.hardware.audio.service; chmod 755 $V/bin/hw/android.hardware.audio.service
# vibrator: LineageOS's service + Samsung's binder extension (libvibratorservice crashes without it)
bash /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-vibrator.sh; h=$V/bin/hw/android.hardware.vibrator-service.legacy; cp --remove-destination ~/oneui9/vibrator_seh $h; chmod 755 $h
# sound: LOS 24's audio HAL and speaker amplifier built for 64-bit
bash /mnt/e/Home/AI/LOS_J3/oneui9/scripts/s2-sound.sh; for x in audio.primary.universal7570.so audio_amplifier.universal7570.so; do cp --remove-destination ~/oneui9/sound/$x $V/lib64/hw/$x; chmod 644 $V/lib64/hw/$x; done
cp --remove-destination ~/oneui9/sound/libtfa98xx_oss.so $V/lib64/; chmod 644 $V/lib64/libtfa98xx_oss.so
# effect list: One UI's audioserver aborts at every sound without audio_effects_sec.xml; our sound driver reads audio_effects.xml
for x in audio_effects.xml audio_effects_sec.xml; do python3 -I -c 'import re,sys;print(re.sub(r"\s*<!--.*?-->","",sys.stdin.read(),flags=re.S).strip())' < ~/los24/frameworks/av/media/libeffects/data/audio_effects.xml > $V/etc/$x; chmod 644 $V/etc/$x; done
# Bluetooth stays off in the first image: One UI switches it on by itself, and it shares the radio chip with Wi-Fi
rm $V/etc/init/bluetooth-service-default.rc
for h in cas@1.2-service media.omx@1.0-service; do rm -f $V/bin/hw/android.hardware.$h $V/etc/init/android.hardware.$h.rc; done
rm -f $V/etc/vintf/manifest/android.hardware.cas@1.2-service.xml
sudo -n true; du -sm $Y | cut -f1; du -sm $Y/* | sort -rn | head -12
# every library a kept file needs must still be there
cat > $W/build/need.py <<'P'
import os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
Y,RE=sys.argv[1:3]; fs=[]
for b in ('lib64','bin','system_ext','product','vendor'):
  for d,_,n in os.walk(f'{Y}/{b}'):
    for x in n:
      p=os.path.join(d,x)
      if not os.path.islink(p) and open(p,'rb').read(5)==b'\x7fELF\x02': fs.append(p)
have={os.path.basename(p) for p in fs}|set(os.listdir(Y+'/lib64'))
bad={}
def one(p): return p,[l.split('[')[1][:-1] for l in subprocess.run([RE,'-d',p],capture_output=True,text=True).stdout.split('\n') if 'NEEDED' in l]
with ThreadPoolExecutor(12) as e:
  for p,ns in e.map(one,fs):
    for n in ns:
      if n not in have: bad.setdefault(n,[]).append(p[len(Y):])
rem=set(open(os.path.dirname(Y.rstrip('/')).replace('/root','')+'/removed-libs.txt').read().split())
import shutil
back=[n for n in bad if n in rem]
for n in back: os.link(f'{sys.argv[3]}/{n}',f'{Y}/lib64/{n}')
if back: print('restored:',*back); os.execv(sys.executable,[sys.executable,'-I']+sys.argv)
for n,u in sorted(bad.items()): print('REMOVED' if n in rem else 'absent ',n,'<-',len(u),*u[:4])
P
python3 -I $W/build/need.py $Y ~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin/llvm-readelf $F/system/system/lib64
