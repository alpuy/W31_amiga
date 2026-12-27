#!/bin/bash
# stress.sh SEEDS - test/stress on the test build (HOSTBIN: another one)
cd "$(dirname "$0")/.."; . tools/env.sh; W=${TMPDIR:-/tmp}/w16amiga/stress_$$; mkdir -p $W build/draw; H=${HOSTBIN:-$PWD/out/w31host}
./build.sh -DW68_APP -c test/stress/stress.c -o build/draw/stress.o 2>build/draw/log || { grep error: build/draw/log; exit 1; }
$LD -T crt/app.ld --gc-sections --emit-relocs --defsym=__stack_size=32768 --defsym=__heap_size=4096 -o build/stress.elf build/appstart.o build/appmain.o build/draw/stress.o build/md_app.o build/apistubs.o $LIBGCC 2>&1 | grep undefined
python3 -I tools/mkres.py $W16/build/w16/WINVER.EXE build/draw.res && python3 tools/mkhunk.py build/stress.elf $W/STRESS.EXE build/draw.res >/dev/null
one(){ d=$W/$1; mkdir -p $d/d; cp -r hd $d/c; cp $W/STRESS.EXE $d/c/WINDOWS/; printf 'w 50000\nq' > $d/script; sed -i 's/^shell=.*/shell=stress.exe/' $d/c/WINDOWS/SYSTEM.INI
 printf '\r\n[Bench]\r\nSeed=%s\r\n' $1 >> $d/c/WINDOWS/SYSTEM.INI; cd $d; timeout 60 qemu-m68k $H stress.exe > log 2>&1; echo "$1 $(grep -a STRESS log || tail -1 log)"; }
export -f one; export W H; seq $1 | xargs -P4 -I{} bash -c 'one {}' | sort -n; rm -rf $W
