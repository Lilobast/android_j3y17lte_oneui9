#!/system/bin/sh
# Before servicemanager starts. Android learns that there is a GPS (service + feature) only with ro.boot.j3gps=1 on the kernel command line,
# or with ro.vendor.j3.gps=1 in /vendor/build.prop unless ro.boot.j3gps=0. The files in the image are empty lists; the real ones are mounted over them.
v=$(getprop ro.boot.j3gps); [ -n "$v" ] || v=$(getprop ro.vendor.j3.gps)
if [ "$v" = 1 ]; then
  mount --bind /vendor/etc/j3gnss/manifest.xml /vendor/etc/vintf/manifest/j3gnss.xml && mount --bind /vendor/etc/j3gnss/feature.xml /vendor/etc/permissions/j3gnss.xml && setprop vendor.j3.gnss.hal 1
  echo "j3gnss: location service declared" > /dev/kmsg
fi
