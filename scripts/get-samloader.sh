#!/bin/bash
# samloader 3.0.0 (topjohnwu/samloader-rs), approved by the user 2026-12-22 for "check-update" and "download" only
set -euo pipefail
D=$HOME/oneui9/tools/samloader-3.0.0; mkdir -p "$D"; cd "$D"
[ -f s.zip ] || curl -fsSL -m 60 -o s.zip https://github.com/topjohnwu/samloader-rs/releases/download/3.0.0/samloader-v3.0.0-linux-x86_64.zip
echo "da8517eaef5934df3717c76c6b4e383b269b145e1adece43674eb93097ab769e  s.zip" | sha256sum -c
unzip -qo s.zip; find . -type f; B=$(find . -type f -name samloader); chmod +x "$B"
"$B" check-update --help; "$B" download --help
