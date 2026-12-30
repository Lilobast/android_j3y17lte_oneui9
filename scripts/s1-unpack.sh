#!/bin/bash
# Stage 1: unpack the donor's system-side partitions in WSL. Reads the zip, never touches a phone.
# Usage: s1-unpack.sh <firmware.zip | AP_*.tar[.md5]> <name>     -> ~/oneui9/<name>/{img,fs}, sizes in ~/oneui9/<name>/sizes.txt
set -euo pipefail
ZIP=$(readlink -f "$1"); NAME=$2; W=$HOME/oneui9/$NAME
B=$HOME/los24/out/host/linux-x86/bin
[ -e "$W" ] && { echo "$W already exists: use another name or remove it yourself"; exit 1; }
[ "$(df --output=avail -BG "$HOME" | tail -1 | tr -dc 0-9)" -ge 60 ] || { echo "need 60 GB free"; exit 1; }
mkdir -p "$W/img" "$W/fs"; cd "$W"
case $ZIP in
*.zip) AP=$(unzip -Z1 "$ZIP" | grep -E '^AP_.*\.tar(\.md5)?$' | head -1); [ -n "$AP" ] || { echo "no AP file in zip"; exit 1; }
       apstream() { unzip -p "$ZIP" "$AP"; };;
*) AP=$(basename "$ZIP"); apstream() { cat "$ZIP"; };;
esac
echo "AP: $AP"
# One pass over the archive; lz4 -dcf copies the data unchanged when it isn't lz4
apstream | tar -xvO --ignore-zeros --wildcards 'super.img*' 2> ap-list.txt | lz4 -dcf > super.sparse
grep -q '^super\.img' ap-list.txt && [ -s super.sparse ] || { cat ap-list.txt; echo "no super.img in AP"; exit 1; }
if [ "$(xxd -p -l4 super.sparse)" = 3aff26ed ]; then "$B/simg2img" super.sparse super.raw && rm super.sparse; else mv super.sparse super.raw; fi
"$B/lpunpack" super.raw img; rm super.raw
printf "%-24s %10s %8s %12s\n" partition image_MiB type files_MiB | tee sizes.txt
one() {
  i=$1; p=$(basename "$i" .img); [ -s "$i" ] || return 0
  case $p in system|system_a|product|product_a|system_ext|system_ext_a|vendor|vendor_a|odm|odm_a) ;; *) return 0;; esac
  rc=0
  if [ "$(xxd -p -s1024 -l4 "$i")" = e2e1f5e0 ]; then t=erofs; "$B/fsck.erofs" --extract="fs/$p" --no-preserve "$i" >"$p.log" 2>&1 || rc=1
  elif [ "$(xxd -p -s1080 -l2 "$i")" = 53ef ]; then t=ext4; mkdir -p "fs/$p"; "$B/debugfs" -R "rdump / fs/$p" "$i" >"$p.log" 2>&1 || rc=1
  else t=unknown; rc=1; fi
  [ $rc = 0 ] || t="$t-FAILED"
  printf "%-24s %10s %8s %12s\n" "$p" "$(( $(stat -c %s "$i") >> 20 ))" "$t" "$(du -sm "fs/$p" 2>/dev/null | cut -f1)" | tee -a sizes.txt
}
export B; export -f one
ls -S img/*.img | xargs -P4 -I{} bash -c 'one {}'
if grep -q FAILED sizes.txt; then echo "some partitions failed: see the .log files in $W"; fi
echo "== properties"
find fs -name build.prop | xargs grep -hE '^ro\.(product\.cpu\.abilist|.*\.cpu\.abilist.*|zygote|build\.version\.(release|sdk|oneui|sep)|build\.PDA|config\.low_ram|hwui\.use_vulkan|board\.(first_)?api_level|vendor\.api_level)' | sort -u | tee props.txt
