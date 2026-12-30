# WSL: compile check of the patched component in an own copy (~/los24 is only read). First run also collects the compile commands (1-2 min).
set -e; C=/mnt/e/Home/AI/LOS_J3/los24/work/phase6/mfc; W=~/los24-kernel/mfc-tree/work; V=external/v4l2_codec2; cd ~/los24
S="v4l2/V4L2Decoder.cpp v4l2/V4L2ComponentFactory.cpp v4l2/V4L2DecodeComponent.cpp components/VideoFramePool.cpp components/VideoFrame.cpp components/DecodeComponent.cpp"
[ -s $W/cc.txt ] && ! grep -q "^/clang" $W/cc.txt || nice -n 19 python3 -I $C/ninja-cmd.py $W/cc.txt $(for s in $S; do echo $V/$s; done)
rm -rf $W/c2; cp -r $V $W/c2; python3 -I $C/android/patch-c2.py $W/c2
for s in $S; do
  c=$(grep -A1 "^# $V/$s\$" $W/cc.txt | tail -1 | sed "s#-I$V/#-I$W/c2/#g; s#-I$V #-I$W/c2 #g")
  o=$W/c2-$(basename $s .cpp).o; rm -f $o; eval "nice -n 19 $c -c $W/c2/$s -o $o" 2>&1 | grep -E "error|warning|note" | head -${N:-12}; [ -s $o ] && echo "$s compiles" || echo "$s FAILED"
done
