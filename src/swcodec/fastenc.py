# fastenc.py <libcodec2_soft_avcenc.so of an apex> <out>: H.264 software encoder with the "high speed" preset instead of "normal" (idea and PC numbers: LineageOS 24, av-avcenc-highspeed-720p.patch).
# C2SoftAvcEnc::setIpeParams: "ldr w9,[x0,#0x178]" (mEncSpeed, right after the 8 flags at 0x170) becomes "mov w9,#4" (IVE_HIGH_SPEED). For every size, not only 720p.
import sys
b=open(sys.argv[1],'rb').read()
old=bytes.fromhex('097841b9')                      # ldr w9,[x0,#0x178]
ctx=(0x3940000A|0x170<<10).to_bytes(4,'little')    # ldrb w10,[x0,#0x170], 4 instructions before
tail=(0x290003EA|(0x1c//4)<<15|31<<10).to_bytes(4,'little') # stp w10,wzr,[sp,#0x1c], right after
hits=[i for i in range(16,len(b)-8,4) if b[i:i+4]==old and b[i-16:i-12]==ctx and b[i+4:i+8]==tail]
assert len(hits)==1,hits; i=hits[0]; out=b[:i]+(0x52800089).to_bytes(4,'little')+b[i+4:]; open(sys.argv[2],'wb').write(out); print('patched at file offset',hex(i))
