#!/bin/bash
# test.sh: j3-modemram in the emulator (build ~2 min, 4 runs of ~15 s). Only the firmware call is replaced (j3_fakecp=<value>, "e" = error)
set -eu; Q=/mnt/e/Home/AI/LOS_J3/oneui9/src/kernel-mem; K=~/oneui9/ekernel; O=~/oneui9/eout-mem; T=~/oneui9/scr/memt; S=~/oneui9/agents/smooth/emu/q; C=~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin; export PATH=$C:$PATH; mkdir -p $T; cd $T
[ -f $O/.copied ] || { rm -rf "${O:?}"; cp -a ~/oneui9/eout $O; touch $O/.copied; }
python3 -I - $Q/j3-modemram.c > $T/t.c <<'P'
import sys; s=open(sys.argv[1]).read(); i=s.index('/* 0 and the register'); j=s.index('static bool __init j3_ram_ok')
print(s[:i]+'''static int fk; static u32 fv; static int __init fs(char *x){ fk = *x == 'e'; if (!fk) fv = simple_strtoul(x, NULL, 0); return 0; } early_param("j3_fakecp", fs);
#include <linux/memblock.h>
static int fr; static int __init frs(char *x){ fr = 1; return memblock_reserve(0x73400000, 0x5C00000); } early_param("j3_fakeres", frs);
static int __init j3_cp_ctrl(u32 *v) { if (fk) return -EIO; *v = fv; return 0; }

'''+s[j:].replace('if (!n)','if (!n && !fr)').replace('ret = of_address_to_resource(n, 0, &r);\n\tof_node_put(n);','if (n) { ret = of_address_to_resource(n, 0, &r); of_node_put(n); } else { r.start = 0x73400000; r.end = 0x78ffffff; ret = 0; }'))
P
F=$K/drivers/soc/samsung/j3-modemram-test.c; mk=$K/drivers/soc/Makefile; cp $mk $T/Makefile.old; trap 'cp $T/Makefile.old $mk; rm -f $F $K/drivers/soc/j3-modemram-test.c' EXIT
cp $T/t.c $K/drivers/soc/j3-modemram-test.c; echo 'obj-y += j3-modemram-test.o' >> $mk
flock ~/oneui9/kernel/build.lock nice -n 19 make -C $K ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu- O=$O KCFLAGS=-Wno-error -j6 Image > $O/build.log 2>&1 || { grep -E "error|undefined" $O/build.log | head; exit 1; }
echo "compiled $(grep -c '^  CC ' $O/build.log)"
clang --target=aarch64-linux-gnu -O1 -ffreestanding -fno-stack-protector -nostdlib -static -fuse-ld=lld -Wl,-e,_start -o init $Q/test-init.c; rm -rf rd; mkdir -p rd/proc rd/dev; cp init rd/; (cd rd; find . | cpio -o -H newc 2>/dev/null) > rd.cpio
G=$(ls ~/oneui9/kernel/out*/usr/gen_init_cpio | head -1); echo 'nod /dev/console 0600 0 0 c 5 1' > nodes; { cat rd.cpio; $G nodes; } | gzip -1 > rd.gz
V="-M virt,gic-version=2 -cpu cortex-a53 -smp 4 -m 1500"; $S/bin/qemu-system-aarch64 -L $S/share/qemu ${V/gic-version=2/gic-version=2,dumpdtb=v.dtb} -nographic > /dev/null 2>&1; D=$O/scripts/dtc/dtc; $D -I dtb -O dts v.dtb > v.dts 2>/dev/null
python3 -I - <<'P'
s=open('v.dts').read(); i=s.rstrip().rindex('};'); s=s[:i]+'''
reserved-memory { #address-cells = <2>; #size-cells = <2>; ranges; modem_ram@73400000 { compatible = "j3,modem-ram"; reg = <0x0 0x73400000 0x0 0x5C00000>; }; };'''+s[i:]; open('m.dts','w').write(s)
P
$D -I dts -O dtb m.dts > m.dtb 2> dtc.err || { grep -v Warning dtc.err; exit 1; }
run(){ timeout $1 $S/bin/qemu-system-aarch64 -L $S/share/qemu $V -accel tcg,thread=multi -nographic -no-reboot -monitor none -kernel $O/arch/arm64/boot/Image -initrd rd.gz $2 -append "rdinit=/init panic=-1 $3" < /dev/null > log.$4 2>&1 || true; }
one(){ run 90 "$DT" "$RES $1" $2; echo "== $3"; tr -d '\r' < log.$2 | grep -aE "T total|T filled|T END|modemram|BUG|WARN|Bad page|panic" | cut -c1-140 || true; }
exec 9> ~/oneui9/scr/emu.lock; flock 9; date  # one emulator at a time
run 10 "" "" p1; run 10 "-dtb m.dtb" "" p2; for x in p1 p2; do echo "probe $x: $(wc -c < log.$x) bytes, $(grep -ac 'Linux version' log.$x) starts"; done
if grep -aq "Linux version" log.p2; then DT="-dtb m.dtb"; RES=; else DT=; RES=j3_fakeres=1; fi; echo "area through: ${DT:-early parameter}"
one "j3_fakecp=0x4" 1 "modem off: must release"; one "j3_fakecp=0x2" 2 "modem has power: must keep"; one "j3_fakecp=e" 3 "firmware error: must keep"; one "j3_fakecp=0 j3_modem=1" 4 "j3_modem=1: must keep"; date
