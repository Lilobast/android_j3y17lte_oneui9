#!/bin/bash
# every PC test: test picture, library path with a made-up driver, raw path (framework + exposure loop)
H=$(dirname "$(readlink -f "$0")"); W=; for f in access open close mmap munmap poll ioctl; do W="$W -Wl,--wrap=$f"; done
R=~/oneui9/agents/cam; t(){ echo "== $1"; shift; "$@" 2>&1 | tail -${N:-6}; }
clean(){ rm -f $R/pc-host-*/fake*.oo; }
clean; t "test picture" bash $H/host.sh address
clean; t "library path" env EXTRA=host/fakedriver LINK="$W" ARGS=pipeline bash $H/host.sh address
clean; t "raw path" env RAW=1 EXTRA=host/fakeraw LINK="$W" ARGS=pipeline bash $H/host.sh address
clean; t "raw path, thread check" env RAW=1 EXTRA=host/fakeraw LINK="$W" ARGS=pipeline bash $H/host.sh thread
clean; t "raw path, broken frames" env LOSSY=1 RAW=1 EXTRA=host/fakeraw LINK="$W" ARGS=pipeline bash $H/host.sh address
clean; t "raw path, photo and video sensor modes" env MODE=1 RAW=1 EXTRA=host/fakeraw LINK="$W" ARGS=pipeline bash $H/host.sh address
N=24 t "exposure and colours" bash $H/raw.sh
