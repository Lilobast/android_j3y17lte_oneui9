cd ~/oneui9/kernel/cam/drivers/media/platform/exynos/fimc-is2
sed -i 's/fimc_is_sensor_dtp((unsigned long)device);/fimc_is_sensor_dtp(\&device->dtp_timer);/' fimc-is-device-sensor.c
sed -i 's/merr("Invalid control class(%d)", vctx, V4L2_CTRL_ID2WHICH(ctrls->which));/merr("Invalid control class(%x)", vctx, ctrls->which);/' fimc-is-video-3aa.c
sed -i 's/if (atomic_read(&_mutex->count) == 0)/if (mutex_is_locked(_mutex))/' interface/fimc-is-interface-library.c
python3 - <<'P'
p='fimc-is-video.c'; s=open(p).read()
a="	cap->device_caps |= vdev->vfl_dir == VFL_DIR_TX ? V4L2_CAP_VIDEO_OUTPUT_MPLANE : V4L2_CAP_VIDEO_CAPTURE_MPLANE;\n"
assert a in s
s=s.replace(a,"	if (vdev->vfl_dir != VFL_DIR_TX)\n		cap->device_caps |= V4L2_CAP_VIDEO_CAPTURE_MPLANE;\n	if (vdev->vfl_dir != VFL_DIR_RX)\n		cap->device_caps |= V4L2_CAP_VIDEO_OUTPUT_MPLANE;\n"); open(p,'w').write(s)
P
bash /mnt/e/Home/AI/LOS_J3/oneui9/src/camera/cd.sh; grep "warning:" ~/oneui9/agents/cam/cd.log | sed 's|.*fimc-is2/||' | cut -c1-170 | sort | uniq -c | sort -rn | head -40
