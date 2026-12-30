# PC (Git Bash): test videos + the CRC of every picture (NV12), decoded by ffmpeg. usage: mk-ref.sh <folder with ffmpeg.exe>
set -e; cd "$(dirname "$0")"; F() { "$FF/ffmpeg.exe" -hide_banner -loglevel error -y "$@"; }; FF=$1
F -i ../../../out/test-25fps.h264 -c copy -frames:v 60 small.h264
F -f lavfi -i "testsrc2=size=1280x720:rate=30" -frames:v 40 -pix_fmt yuv420p -c:v libx264 -profile:v high -level 3.1 -preset slow -crf 46 -bf 2 -x264-params slices=1:sliced-threads=0:threads=1 -f h264 hd.h264
for n in small hd; do F -i $n.h264 -fps_mode passthrough -pix_fmt nv12 -f rawvideo $n.nv12; python - $n <<'P'
import sys,zlib
n=sys.argv[1]; s={'small':320*240,'hd':1280*720}[n]*3//2; b=open(n+'.nv12','rb').read(); assert len(b)%s==0
open(n+'.crc','w',newline='\n').write(''.join('%08x\n'%zlib.crc32(b[i:i+s]) for i in range(0,len(b),s))); print(n,len(b)//s,'pictures')
P
rm $n.nv12; done; ls -l small.* hd.*
