#!/bin/bash
# Resume the S24 FE AP download, then unpack and check it. Stops at the first failure.
set -euo pipefail
S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; D=/mnt/e/Home/AI/LOS_J3/Firmware/SM-S721B_EUX_S721BXXSGEZK1; V=S721BXXSGEZK1
free -m | sed -n 2p
ok=0; for n in 1 2 3; do
  if $HOME/oneui9/tools/samloader-3.0.0/samloader download -m SM-S721B -r EUX -v $V/S721BOXMGEZK1/$V/$V -s ap -j 4 -d $D; then ok=1; break; fi; echo "attempt $n failed"; ls -la $D; sleep 5; done
[ $ok = 1 ] || { echo DOWNLOAD_FAILED; exit 1; }
F=$(ls $D/AP_*.tar.md5); ls -la "$F"
# left over from the failed first run: only an empty skeleton is removed
if [ -d ~/oneui9/s24fe ]; then rm -f ~/oneui9/s24fe/{ap-list.txt,super.sparse}; rmdir ~/oneui9/s24fe/{img,fs} ~/oneui9/s24fe; fi
bash $S/s1-unpack.sh "$F" s24fe; echo UNPACK_OK
bash $S/s1-check.sh s24fe; echo CHECK_DONE
