# WSL: adds every init step that crashes in the emulator (missing Exynos hardware) to the blacklist, until init runs
H=/mnt/e/Home/AI/LOS_J3/los24/work/phase6/mfc/emu; R=~/los24-kernel/mfc-tree/work/kemu/ring.txt; e=$((SECONDS+${L:-90}))
while [ $SECONDS -lt $e ]; do T=${S:-14} bash $H/kemu.sh > /tmp/mfc-kemu.log 2>&1
  grep -q "====" $R && { echo "init runs"; break; }
  f=$(grep -B1 "do_one_initcall" $R | grep -v "do_one_initcall" | tail -1 | sed -E 's/.*\] ([A-Za-z0-9_.]+)\+0x.*/\1/'); p=$(grep -c "Kernel panic" $R)
  [ -n "$f" ] && [ $p -gt 0 ] || { echo "no crash found"; tail -4 $R | cut -c1-170; break; }
  grep -q "\b$f\b" $H/blacklist && { echo "again $f"; break; }; echo "skip $f"; echo -n ",$f" >> $H/blacklist; done
