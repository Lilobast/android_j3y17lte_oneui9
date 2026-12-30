# s2-bootanim.py <bootanimation>: the donor's logo files are 1080x2340; the program scales them to the screen size, which
# squeezes them on 720x1280. Decode at 720x1560 (right shape) and copy only rows 140..1419 to the 720x1280 surface.
# The main display uses the routine around 0xa2b4 (0xabdc is the one for a second display). Moving the layer instead does
# not work: SurfaceFlinger ignores the position of a layer whose buffer has a destination frame.
import sys,os,struct
p=sys.argv[1]; d=bytearray(open(p,'rb').read())
def w(a): return struct.unpack_from('<I',d,a)[0]
def put(a,old,new): assert w(a)==old,(hex(a),hex(w(a)),hex(old)); struct.pack_into('<I',d,a,new)
assert w(0xa2b4)==0x29439664 and w(0xa2cc)>>26==0x25                                    # ldp w4,w5,[x19,#0x1c] ... bl log
put(0xa2b8,0x52800080,0x5280c309)                                                       # was a log argument: mov w9,#1560
put(0xa2c4,0x290e1664,0x290e2664)                                                       # stp w4,w9,[x19,#0x70]: size to decode
put(0xa2cc,w(0xa2cc),0xd503201f)                                                        # log call dropped (its arguments are gone)
put(0xa30c,0xfd403a60,0xfc5c83a0)                                                       # second screen rectangle: keep the real height
for a in (0xa3f8,0xa410,0xa6c4): put(a,0x294e0e62,0x29438e62)                           # surface size: the real screen size
put(0xccd8,0x2a1f03f9,0x52801199)                                                       # copy loop: first source row 140 ...
put(0xcd04,0xb94027e8,0x5280b188)                                                       # ... up to row 1420
m=os.stat(p).st_mode&0o777; os.unlink(p); open(p,'wb').write(d); os.chmod(p,m); print('boot animation: 720x1560, middle 1280 rows shown')
