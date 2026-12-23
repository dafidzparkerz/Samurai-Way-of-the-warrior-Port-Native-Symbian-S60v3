#!/bin/bash
# build.sh [extra flags]: build/armprof.elf, the engine compiled as for the E63 (ARMv5, soft float), for prof.py
set -e; cd "$(dirname "$0")"; R=../..; B=$R/build/armprof; mkdir -p $B
T=${GCCE_BIN:-$HOME/symbian/toolchain/bin}/arm-none-symbianelf
F="-O2 -fno-unit-at-a-time -fno-strict-aliasing -fomit-frame-pointer -march=armv5t -mapcs -msoft-float -fno-exceptions -fno-rtti -w -DRSTATS -I$R/symbian/inc -I$R/src -I$R/src/game $*"
O=""
for f in $R/src/*.cpp $R/src/game/*.cpp $R/symbian/src/slibc.cpp harness.cpp; do o=$B/$(basename $f .cpp).o; $T-g++ $F -c $f -o $o; O="$O $o"; done
$T-as start.s -o $B/start.o; $T-as stubs.s -o $B/stubs.o
LG=$(dirname $($T-g++ -print-libgcc-file-name))
$T-ld -T link.ld -o $B/armprof.elf $B/start.o $B/stubs.o $O -L$LG -lgcc
$T-nm -C -n $B/armprof.elf > $B/armprof.sym
ls -l $B/armprof.elf
