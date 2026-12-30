H=/mnt/e/Home/AI/LOS_J3/oneui9/src/camera/hal/host/host.sh
W=; for f in open ioctl poll mmap munmap close access; do W="$W -Wl,--wrap=$f"; done
EXTRA=host/fakedriver ARGS=1 LINK="$W" bash $H $1
rm -f ~/oneui9/agents/cam/host-*/fakedriver.oo
