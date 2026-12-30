#!/bin/bash
# Stage 1 processor check on an unpacked donor. Usage: s1-check.sh <name>   (after s1-unpack.sh)
S=$(dirname "$(readlink -f "$0")"); C=$HOME/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin; B=$HOME/los24/out/host/linux-x86/bin
cd "$HOME/oneui9/$1" || exit 1
R=fs/system; [ -d fs/system/system ] && R=fs/system/system; mkdir -p apex
for a in runtime art tethering; do f=$(ls -S $R/apex/com.*android.$a*.*apex 2>/dev/null | head -1); [ -n "$f" ] || { echo "no $a apex"; continue; }
  t=apex/$a; mkdir -p $t/r; if unzip -Z1 "$f" | grep -qx original_apex; then unzip -qo "$f" original_apex -d $t; unzip -qo $t/original_apex apex_payload.img -d $t; else unzip -qo "$f" apex_payload.img -d $t; fi
  if [ "$(xxd -p -s1080 -l2 $t/apex_payload.img)" = 53ef ]; then "$B/debugfs" -R "rdump / $t/r" $t/apex_payload.img >/dev/null 2>&1; else "$B/fsck.erofs" --extract=$t/r --overwrite --no-preserve $t/apex_payload.img >/dev/null 2>&1; fi; done
echo "== core"; python3 -I "$S/s1-isa.py" "$C/llvm-objdump" isa-core.tsv apex $R/bin $R/lib64/{libhwui,libgui,libui,libbinder,libc++,libandroid_runtime,libutils,libbase,libinputflinger,libandroid_servers}.so | head -22
echo "== lib64"; python3 -I "$S/s1-isa.py" "$C/llvm-objdump" isa-lib64.tsv $R/lib64 fs/system_ext/lib64 | head -12
python3 -I - <<'P'
import collections
for n in ('isa-core.tsv','isa-lib64.tsv'):
    t=collections.Counter(); f=collections.Counter()
    for l in open(n):
        for x in l.rstrip('\n').split('\t')[3].split(): k,v=x.split('='); t[k]+=int(v); f[k]+=1
    print(n,{k:(v,f[k]) for k,v in t.items()})
P
