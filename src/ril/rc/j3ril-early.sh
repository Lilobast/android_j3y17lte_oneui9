#!/system/bin/sh
# Before servicemanager starts. Normal boot: One UI stays "without telephony". Boot with androidboot.j3ril=1 on the kernel command line:
# the radio services and telephony features are declared (by bind mounts, the image itself stays the same).
if [ "$(getprop ro.boot.j3ril)" = 1 ]; then
  mount --bind /vendor/etc/j3ril/manifest /vendor/etc/vintf/manifest; mount --bind /vendor/etc/j3ril/permissions /vendor/etc/permissions
  # two SIM slots, only if the phone's own record (EFS, read-only) says 2
  if /vendor/bin/j3ril slots > /dev/null; [ $? = 2 ] && mount --bind /vendor/etc/j3ril/j3radio2.xml /vendor/etc/vintf/manifest/j3radio.xml; then setprop vendor.j3.simcount 2; fi
  echo "j3ril: telephony declared" > /dev/kmsg
else setprop ro.radio.noril yes; fi
