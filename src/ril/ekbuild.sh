#!/bin/bash
# ekbuild.sh: emulator kernel with the EFS write guard (private copy of ~/oneui9/ekernel; no modem driver, only its switch and the guard marker)
set -e; P=/mnt/e/Home/AI/LOS_J3/oneui9/src/ril; W=~/oneui9/agents/ril; T=$W/ek; O=$W/eo
if [ ! -d $T ]; then rm -rf $T.tmp; nice -n 19 ionice -c3 cp -a ~/oneui9/ekernel $T.tmp; mv $T.tmp $T; fi
mkdir -p $O; cp ~/oneui9/eout/.config $O/.config
python3 -I $P/kernel-ro.py $T; D=$T/drivers/misc/j3_modem; mkdir -p $D; cp ~/oneui9/kernel/ril/drivers/misc/j3_modem/{j3_modem_gate.c,j3_modem.h} $D/; echo "obj-y += j3_modem_gate.o" > $D/Makefile
grep -q j3_modem/ $T/drivers/misc/Makefile || echo "obj-y += j3_modem/" >> $T/drivers/misc/Makefile
export PATH=~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin:$PATH; M="make -C $T O=$O ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu- KCFLAGS=-Wno-error"
r=0; flock ~/oneui9/kernel/build.lock bash -c "$M olddefconfig > /dev/null; nice -n 19 $M -j6 Image" > $W/ek.log 2>&1 || r=$?
grep -E "error:|undefined" $W/ek.log | head; echo "rc=$r"; ls -la $O/arch/arm64/boot/Image; date; exit $r
