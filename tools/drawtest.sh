#!/bin/bash
# drawtest.sh SEEDS [COUNT] - the same random drawing without the blitter and
# with it (the test build's emulation of one) must leave the same screen
cd "$(dirname "$0")/.."; W=${TMPDIR:-/tmp}/w16amiga/draw; mkdir -p $W; tools/draw.sh $W/DRAW.EXE >/dev/null || exit 1
H=${HOSTBIN:-$PWD/out/w31host}
one(){ d=$W/$1_$2; rm -rf $d; mkdir -p $d/d; cp -r hd $d/c; cp $W/DRAW.EXE $d/c/WINDOWS/; printf 'w 100\ns a.ppm\nq' > $d/script
 sed -i 's/^shell=.*/shell=draw.exe/' $d/c/WINDOWS/SYSTEM.INI; printf '\r\n[Amiga]\r\nBlitter=%s\r\n[Bench]\r\nSeed=%s\r\nCount=%s\r\n' $2 $1 $3 >> $d/c/WINDOWS/SYSTEM.INI
 cd $d; timeout 60 qemu-m68k ${4:-$H} draw.exe > log 2>&1 || echo "seed $1 mode $2: exit $? $(tail -1 log)"; [ -f a.ppm ] && md5sum < a.ppm | cut -c1-32 > sum; }
export -f one; export W H
for s in $(seq $1); do for m in 0 1 2; do echo $s $m ${2:-1500}; done; done | xargs -P4 -L1 bash -c 'one $0 $1 $2'
bad=0; for s in $(seq $1); do for m in 1 2; do [ -s $W/${s}_0/a.ppm ] && [ -s $W/${s}_$m/a.ppm ] && cmp -s $W/${s}_0/sum $W/${s}_$m/sum || { echo "seed $s: mode $m differs"; bad=$((bad+1)); }; done; done; echo "$1 seeds, $bad differences"
