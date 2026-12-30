#!/bin/bash
# pack.sh: gps-live.tar for a test on the phone without a new image (live.sh). Contains Samsung's files: stays on this PC and the phone
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/gnss; O=~/oneui9/agents/gps/out; T=$(mktemp -d); mkdir $T/j3gps; cp -a $O/gps32 $O/j3gps $O/test/j3gnss_test $T/j3gps/; cp $P/live.sh $T/j3gps/; chmod 755 $T/j3gps/{j3gps,j3gnss_test,live.sh}
tar --owner=0 --group=0 --numeric-owner -C $T -cf /mnt/e/Home/AI/LOS_J3/oneui9/agents/gps/gps-live.tar j3gps; rm -rf $T; ls -la /mnt/e/Home/AI/LOS_J3/oneui9/agents/gps/gps-live.tar; sha256sum /mnt/e/Home/AI/LOS_J3/oneui9/agents/gps/gps-live.tar
