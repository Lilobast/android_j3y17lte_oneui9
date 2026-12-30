# emulator only: software graphics (ANGLE on SwiftShader), memory allocator without the Exynos ION heap
setprop vendor.hwc.drm.device /dev/dri/card0
setprop persist.graphics.egl angle
# no GPU: the boot animation starves SurfaceFlinger, and everything needs longer limits
setprop debug.sf.nobootanimation 1
setprop ro.hw_timeout_multiplier 10
chmod 711 /data; rm -f /data/local/tmp/log.txt
echo "oneui9: emu.sh done $(getprop persist.graphics.egl) $(ls /dev/dri)" > /dev/kmsg
