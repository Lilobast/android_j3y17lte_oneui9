#!/bin/bash
# commit 1: the unchanged 3.18 files; commit 2: the port (so that the difference shows the work)
set -e; K=~/oneui9/kernel/cam; S=~/los24-ref/kernel-3.18-exynos7570; cd $K
git status --short | grep -v "fimc-is2" ; git log --oneline -2; git branch --show-current
P=drivers/media/platform/exynos/fimc-is2; n=0
for f in $(find $P -type f | sort); do
  if [ -f $S/$f ] && [ "$(basename $f)" != Makefile ] && [ "$(basename $f)" != Kconfig ]; then
    h=$(git hash-object -w $S/$f); git update-index --add --cacheinfo 100644,$h,$f; n=$((n+1)); fi
done
echo "stock files: $n"; export GIT_AUTHOR_NAME=builder GIT_AUTHOR_EMAIL=builder@build GIT_COMMITTER_NAME=builder GIT_COMMITTER_EMAIL=builder@build
git commit -q -m "media: fimc-is2: unchanged files of the Samsung 3.18 kernel (Exynos 7570, S5K3L2, S5K5E3)" -m "Not built yet: no Makefile. The next commit ports them to 4.19."
git log --oneline -2
