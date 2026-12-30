#!/system/bin/sh
# oneui9-tune.sh: test settings without a new flash. Runs as root before Android starts. Reads "key number" lines from /data/local/o9tune.txt,
# a file only root (TWRP) can write. Only the keys below, only whole numbers up to 9 digits; anything else is ignored. No file: only the defaults at the end.
F=/data/local/o9tune.txt; [ -f $F ] && [ ! -L $F ] && [ "$(stat -c %u $F)" = 0 ] || F=/dev/null
bg=1
while read -r k n x; do
 case $n in ''|*[!0-9]*|??????????*) continue;; esac
 case $k in
  madvise) for f in odex vdex art; do setprop dalvik.vm.madvise.${f}file.size $n; done;;
  read_ahead_kb) echo $n > /sys/block/mmcblk0/queue/read_ahead_kb;;
  swappiness|extra_free_kbytes|watermark_scale_factor|vfs_cache_pressure) echo $n > /proc/sys/vm/$k;;
  # 0: each app loads the graphics driver itself, as in test8
  glpreload) [ $n = 0 ] && setprop ro.zygote.disable_gl_preload true;;
  # processes without a screen that Android keeps ready: Samsung's default is 24
  empty_max) setprop ro.slmk.dha_empty_max $n;;
  # 0: SurfaceFlinger's own timing, as in test8; other values: nanoseconds before the display's refresh
  sf) for t in late early earlyGl; do setprop debug.sf.$t.sf.duration $n; done; [ $n = 0 ] && { setprop debug.sf.use_phase_offsets_as_durations 0; for t in late early earlyGl; do setprop debug.sf.$t.sf.duration ""; setprop debug.sf.$t.app.duration ""; done; };;
  # PageBoost's time limit per app start in ms (0: off)
  pageboost) setprop vendor.oneui9.pageboost $([ $n = 0 ] && echo 0 || echo 1); setprop ro.config.pageboost.active_launch.timeout $n;;
  # MB of interface code kept in memory (0: off)
  pin_mb) setprop vendor.oneui9.pin_mb $n; setprop vendor.oneui9.pin $([ $n = 0 ] && echo 0 || echo 1);;
  # 0: background programs may use all 4 cores, as in test9
  bgcores) bg=$n;;
  # 1: BFQ storage scheduler (serves the program on the screen first); only with a kernel that has it, otherwise nothing changes
  iosched) [ $n = 1 ] && echo bfq > /sys/block/mmcblk0/queue/scheduler;;
  *) continue;;
 esac
 echo "oneui9: tune $k $n" > /dev/kmsg
done < $F
# default; a ro. property can be set only once, so the file above wins
[ -n "$(getprop ro.slmk.dha_empty_max)" ] || setprop ro.slmk.dha_empty_max 16
[ -n "$(getprop vendor.oneui9.pageboost)" ] || { setprop ro.config.pageboost.active_launch.timeout 600; setprop vendor.oneui9.pageboost 1; }
[ -n "$(getprop vendor.oneui9.pin)" ] || { setprop vendor.oneui9.pin_mb 38; setprop vendor.oneui9.pin 1; }
# programs in the background get 2 of the 4 cores, so an animation never waits behind them for a core
[ $bg = 0 ] || for g in background restricted; do echo 0-1 > /dev/cpuset/$g/cpus; done
