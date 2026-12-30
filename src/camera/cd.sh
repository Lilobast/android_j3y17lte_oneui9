#!/bin/bash
# cd.sh: compile only the camera folder in its own output folder, print the first errors per file
export OUT=~/oneui9/kernel/out-cam-dev; mkdir -p $OUT; [ -f $OUT/.config ] || cp ~/oneui9/kernel/out-cam/.config $OUT/
L=~/oneui9/agents/cam/cd.log
bash /mnt/e/Home/AI/LOS_J3/oneui9/src/camera/kb.sh -k drivers/media/platform/exynos/fimc-is2/ > $L 2>&1
echo "errors: $(grep -c 'error:' $L) files with errors: $(grep 'error:' $L | cut -d: -f1 | sort -u | wc -l) objects: $(find $OUT/drivers/media/platform/exynos/fimc-is2 -name '*.o' | wc -l)"
grep 'error:' $L | sed 's|.*/fimc-is2/||' | sort -u | awk -F: '{c[$1]++; if (c[$1]<='${N:-6}') print}' | cut -c1-${W:-230} | head -${H:-90}
tail -1 $L
