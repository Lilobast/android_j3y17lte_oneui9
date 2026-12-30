#!/system/bin/sh
# EFS is not mounted on One UI, so the Wi-Fi driver would use its built-in 00:00:0F:... address.
# Give it a stable, locally administered one made from the serial number. Never reads or writes EFS.
# No newline: the parameter holds exactly 17 characters + NUL and the kernel refuses anything longer.
P=/sys/module/scsc_wlan/parameters/mac_addr
s=$(getprop ro.serialno | sha256sum); a=02
for i in 0 2 4 6 8; do a=$a:${s:$i:2}; done
[ ${#a} = 17 ] && [ -w $P ] && echo -n $a > $P && echo "oneui9: wifi address set" > /dev/kmsg
