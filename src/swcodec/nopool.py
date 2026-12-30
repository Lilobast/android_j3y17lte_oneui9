# nopool.py <libcodec2_soft_avcenc.so of an apex> <out>: H.264 software encoder without the permanent thread pool of Android 17.
# Found by LineageOS 24 (2026-12-25, libavc-encoder-thread-pool-livelock.patch): idle workers of the pool spin as long as a frame is open; when the camera needs the cores too, recording falls to ~13 fps.
# C2SoftAvcEnc::initEncoder(): mKeepThreadsActive = avc_keep_threads_active(), compiled in as "mov w8,#1"; becomes "mov w8,#0". The encoder then makes its threads per frame, as before Android 17.
import sys
b=open(sys.argv[1],'rb').read(); one=bytes.fromhex('28008052'); st=(0x39000000|0x177<<10|19<<5|8).to_bytes(4,'little')  # mov w8,#1 ... strb w8,[x19,#0x177]
hits=[i for i in range(12,len(b)-4,4) if b[i:i+4]==st]; assert len(hits)==1,hits; i=hits[0]-12; assert b[i:i+4]==one,b[i:i+4].hex()
open(sys.argv[2],'wb').write(b[:i]+bytes.fromhex('08008052')+b[i+4:]); print('patched at file offset',hex(i))
